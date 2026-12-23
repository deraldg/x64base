#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for tools/git/pr_batch.py and queue_rows.py: what goes into a batch, how it is joined, and the dev queue rows it writes
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/test_pr_batch.py
# invoked_by: by hand
"""Offline tests for pr_batch.py: no GitHub, no engine. Stdlib only:

    python tools/git/test_pr_batch.py
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pr_batch as pb  # noqa: E402

pq, qr = pb.pq, pb.qr
HEAD = ",".join(qr.dq.COLS)


def row(n, title="t", status="open", note="", **kw):
    r = {"ITEM": f"DQ-{n:04d}", "TITLE": title, "KIND": "fix", "PRIORITY": "P2", "SIZE": "S",
         "STATUS": status, "RAISED": "2026-12-01", "NOTE": note}
    return qr._line({**r, **kw})


def table(*rows):
    return "\n".join([HEAD, *rows]) + "\n"


def pr(n, body="", **kw):
    for k, v in (("head", f"claude/l{n}"), ("base", "development"), ("checks", "green"),
                 ("files", [f"src/{n}.cpp"])):
        kw.setdefault(k, v)
    return pq.Pr(number=n, title=f"PR {n}", created=f"2026-12-01T00:{n:02d}", body=body, **kw)


def choose(*prs, without=(), max_code=6, base="development", closed=None):
    b = pb.choose(pq.order_queue(list(prs), closed or {}), base, set(without), max_code,
                  code=lambda p: p.files[0].startswith("src"))
    return [p.number for p in b.taken], {p.number: why for p, why in b.left}


class ChoiceTests(unittest.TestCase):
    def test_a_stack_and_a_declared_order_ride_together(self):
        taken, left = choose(pr(3, base="claude/l1"), pr(1), pr(2, "Depends-on: #3"))
        self.assertEqual((taken, left), ([1, 3, 2], {}))

    def test_what_stays_out_and_why(self):
        taken, left = choose(
            pr(1, draft=True), pr(2, checks="red"), pr(3, checks="running"), pr(4, fork=True),
            pr(5, "**Safe to merge:** not yet: needs a Windows run"), pr(6, "Depends-on: #1"),
            pr(7, "Depends-on: #90"), pr(8, base="claude/project-thread-s6mew5"), pr(9), pr(10),
            without=[10], closed={90: "closed"})
        self.assertEqual(taken, [9])
        self.assertEqual(sorted(left), [1, 2, 3, 4, 5, 6, 7, 10])
        self.assertIn("needs a Windows run", left[5])
        self.assertIn("#1, which is not in this batch", left[6])

    def test_a_clash_on_github_is_still_tried(self):
        self.assertEqual(choose(pr(1, mergeable_state="dirty"))[0], [1])

    def test_documents_do_not_count_against_the_code_limit(self):
        taken, left = choose(pr(1), pr(2), pr(3, files=["docs/a.md"]), max_code=1)
        self.assertEqual((taken, list(left)), ([1, 3], [2]))

    def test_the_site_batch_takes_the_whole_line(self):
        site = dict(base=pq.SITE_BRANCH, behind=3)
        self.assertEqual(choose(pr(1, **site), pr(2, **site), pr(3), base=pq.SITE_BRANCH)[0], [1, 2])

    def test_the_queue_does_not_offer_what_a_batch_holds(self):
        body = pb.render(pb.Batch(taken=[pr(1)]), "development")
        placed = {p.number: p for p in pq.order_queue([pr(1), pr(2, body)])}
        self.assertEqual([placed[1].state, placed[2].state], ["WAIT", "READY"])
        self.assertIn("batch #2", placed[1].why[0])


class QueueRowTests(unittest.TestCase):
    def test_neighbouring_rows_join(self):
        base = table(row(1), row(2))
        ours, theirs = table(row(1, status="done"), row(2), row(3)), table(row(1), row(2, "new"), row(4))
        self.assertEqual(qr.join(base, ours, theirs),
                         table(row(1, status="done"), row(2, "new"), row(3), row(4)))

    def test_real_clashes_are_refused(self):
        base = table(row(1))
        for ours, theirs, says in ((table(row(1, "a")), table(row(1, "b")), "both change the row of DQ-0001"),
                                   (table(row(1), row(2, "a")), table(row(1), row(2, "b")), "another number"),
                                   (table(), table(row(1, "b")), "both change")):
            with self.assertRaisesRegex(qr.Clash, says):
                qr.join(base, ours, theirs)

    def body(self, text, *rows, already=()):
        return qr.apply_body(table(*rows), text, 7, "2026-12-22", set(already), set())

    def test_new_rows_get_the_next_numbers(self):
        text, did = self.body('```dev-queue\nITEM,TITLE,KIND,PRIORITY,SIZE,DEPENDS\n'
                              'NEW-1,"Read, then write",feature,P3,M,\nNEW-2,Next,fix,P3,S,NEW-1 DQ-0005\n```\n',
                              row(5))
        items = {i["ITEM"]: i for i in qr.csv.DictReader(text.splitlines())}
        self.assertEqual(items["DQ-0006"]["TITLE"], "Read, then write")
        self.assertEqual(items["DQ-0006"]["RAISED"], "2026-12-22")
        self.assertEqual(items["DQ-0007"]["DEPENDS"], "DQ-0006 DQ-0005")
        self.assertEqual(len(did), 2)

    def test_item_line_marks_done_unless_the_pr_said_otherwise(self):
        text, _ = self.body("Item: DQ-0001", row(1, note="a"), row(2))
        self.assertEqual(text, table(row(1, status="done", note="a; PR 7 merged 2026-12-22 PT"), row(2)))
        self.assertEqual(self.body("Item: DQ-0001", row(1), already=["DQ-0001"])[1], [])
        kept = self.body("Item: DQ-0001\n\n```dev-queue\nITEM,STATUS,NOTE\nDQ-0001,open,half done\n```", row(1))
        self.assertEqual(kept[0], table(row(1, note="half done")))

    def test_a_bad_block_is_refused_whole(self):
        for text, says in (("```dev-queue\nITEM,WHO\nNEW,x\n```", "WHO"),
                           ("```dev-queue\nITEM,TITLE\nNEW,a,b\n```", "too many cells"),
                           ("```dev-queue\nITEM,TITLE\nDQ-0009,a\n```", "not in the queue"),
                           ("```dev-queue\nITEM,TITLE,KIND\nNEW,a,wish\n```", "KIND 'wish'")):
            with self.assertRaisesRegex(qr.Clash, says):
                self.body(text, row(1))


class AddedRowTests(unittest.TestCase):
    BASE = "# Map\n\n| a | 1 |\n| b | 2 |\n"

    def test_both_sides_add_rows(self):
        self.assertEqual(qr.join_added(self.BASE, self.BASE + "| c | 3 |\n", self.BASE + "| d | 4 |\n| e | 5 |\n"),
                         self.BASE + "| c | 3 |\n| d | 4 |\n| e | 5 |\n")
        # ours may have changed other lines, and one row added by both stays one row
        self.assertEqual(qr.join_added(self.BASE, "# Map 2\n\n| a | 1 |\n| b | 2 |\n| c | 3 |\n",
                                       self.BASE + "| c | 3 |\n"),
                         "# Map 2\n\n| a | 1 |\n| b | 2 |\n| c | 3 |\n")

    def test_a_reworded_row_and_a_new_one(self):
        self.assertEqual(qr.join_added(self.BASE, self.BASE + "| c | 3 |\n", "# Map\n\n| a | 1 |\n| b | 9 |\n| d | 4 |\n"),
                         "# Map\n\n| a | 1 |\n| b | 9 |\n| c | 3 |\n| d | 4 |\n")

    def test_anything_else_is_refused(self):
        ours = self.BASE + "| c | 3 |\n"
        for mine, theirs, says in (
                (self.BASE.replace("| 2 |", "| 8 |"), self.BASE.replace("| 2 |", "| 9 |"), "both change the row for b"),
                (ours, self.BASE + "Some words.\n", "more than table rows"),
                (ours, self.BASE.replace("| a | 1 |\n", ""), "row for a was removed"),
                (self.BASE.replace("| 2 |", "| 9 |"), self.BASE + "| d | 4 |\n", "row above"),
                (ours, self.BASE + "| c | 4 |\n", "both add a row for c")):
            with self.assertRaisesRegex(qr.Clash, says):
                qr.join_added(self.BASE, mine, theirs)


class JoinTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "r"
        self.root.mkdir()
        self.git("init", "-q", "-b", "development")
        for k, v in (("user.name", "t"), ("user.email", "t@t"), ("core.hooksPath", "/dev/null"),
                     ("core.autocrlf", "false")):
            self.git("config", k, v)
        self.commit({"a.txt": "1\n", pb.QUEUE_CSV: table(row(1), row(2))})
        self.git("update-ref", "refs/remotes/origin/development", "HEAD")

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        return pb.git(self.root, *args)

    def commit(self, files):
        for name, text in files.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8", newline="\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")

    def lane(self, n, files, body="", **kw):
        self.git("checkout", "-q", "-b", f"claude/l{n}", kw.pop("start", "development"))
        self.commit(files)
        p = pr(n, body, files=list(files), sha=self.git("rev-parse", "HEAD").strip(), **kw)
        self.git("checkout", "-q", "development")
        return p

    def join(self, *prs, alone=(), read=()):
        wt = Path(self.tmp.name) / "wt"
        batch = pb.choose(pq.order_queue(list(prs)), "development", set(), 9, code=lambda p: True)
        return pb.join(self.root, wt, "claude/batch-t", "origin/development", batch, "o", "2026-12-22",
                       list(alone), set(read)), wt

    def test_rows_join_and_a_text_clash_leaves_one_out(self):
        b, wt = self.join(
            self.lane(1, {pb.QUEUE_CSV: table(row(1, status="done"), row(2)), "b.txt": "b\n"}, "Item: DQ-0001"),
            self.lane(2, {pb.QUEUE_CSV: table(row(1), row(2, "changed"))}),
            self.lane(3, {"a.txt": "3\n"}),
            self.lane(4, {"a.txt": "4\n"}),
            self.lane(5, {"c.txt": "c\n"}, "Depends-on: #4"),
            self.lane(6, {"d.txt": "d\n"}, "Item: DQ-0002"))
        self.assertEqual([p.number for p in b.taken], [1, 2, 3, 6])
        self.assertEqual([(p.number, why) for p, why in b.left],
                         [(4, "it clashes in a.txt"), (5, "it needs #4, which was left out")])
        self.assertEqual((wt / "a.txt").read_text(), "3\n")
        self.assertEqual((wt / pb.QUEUE_CSV).read_text(encoding="utf-8"), table(
            row(1, status="done"), row(2, "changed", status="done", note="PR 6 merged 2026-12-22 PT")))
        self.assertEqual(self.git("status", "--porcelain"), "")
        # each pull request keeps its commits and the subject other tools read
        log = pb.git(wt, "log", "--first-parent", "--format=%s", "origin/development..HEAD").splitlines()
        self.assertEqual(log[::-1], ["Merge pull request #1 from o/claude/l1", "Merge pull request #2 from o/claude/l2",
                                     "Merge pull request #3 from o/claude/l3", "Merge pull request #6 from o/claude/l6",
                                     "Batch: dev queue rows"])
        for p in b.taken:
            pb.git(wt, "merge-base", "--is-ancestor", p.sha, "HEAD")

    def test_new_rows_in_the_search_map_join(self):
        f = pb.ADDED_ROWS[0]
        self.commit({f: "| a | 1 |\n"})
        self.git("update-ref", "refs/remotes/origin/development", "HEAD")
        b, wt = self.join(self.lane(1, {f: "| a | 1 |\n| b | 2 |\n"}),
                          self.lane(2, {f: "| a | 1 |\n| c | 3 |\n", pb.QUEUE_CSV: table(row(1), row(2, "y"))}),
                          self.lane(3, {f: "| z | 9 |\n"}))
        self.assertEqual([p.number for p in b.taken], [1, 2])
        self.assertEqual([why for _, why in b.left], [f"it clashes in {f}: the row for a was removed or renamed"])
        self.assertEqual((wt / f).read_text(encoding="utf-8"), "| a | 1 |\n| b | 2 |\n| c | 3 |\n")

    def test_rows_of_a_pull_request_merged_on_its_own(self):
        new = "```dev-queue\nITEM,TITLE,KIND,LANE,PRIORITY,SIZE\nNEW,%s,fix,AIF-082,P3,S\n```"
        b, wt = self.join(self.lane(1, {"b.txt": "b\n"}, new % "second"),
                          alone=[(8, new % "first"), (9, "Item: DQ-0001"), (10, new % "bad" + "\n```dev-queue\nX\n1\n```")])
        text = (wt / pb.QUEUE_CSV).read_text(encoding="utf-8")
        self.assertRegex(text, r"(?m)^DQ-0003,first,.*PR 8,")
        self.assertRegex(text, r"(?m)^DQ-0004,second,.*PR 1,")
        self.assertRegex(text, r"(?m)^DQ-0001,.*,done,")
        self.assertEqual(b.rows_from, [8, 9])   # 10 failed, so the next batch tries it again
        self.assertIn("\nQueue rows from: #8, #9\n", pb.render(b, "development"))

    def test_a_second_batch_does_not_write_the_same_rows_again(self):
        new = "```dev-queue\nITEM,TITLE,KIND,LANE,PRIORITY,SIZE\nNEW,once,fix,AIF-082,P3,S\n```"
        b, wt = self.join(self.lane(1, {"b.txt": "b\n"}, new), read=[1])
        self.assertEqual([p.number for p in b.taken], [1])
        self.assertNotIn("once", (wt / pb.QUEUE_CSV).read_text(encoding="utf-8"))
        self.assertIn("an earlier batch wrote its queue rows", b.rows[0])

    def test_which_merged_pull_requests_still_have_rows_to_write(self):
        def closed(n, body, merged="2026-12-22T10:00:00Z", base="development"):
            return {"number": n, "body": body, "merged_at": merged, "base": {"ref": base}}
        item = "Item: DQ-0001"
        got = pb.merged_alone([
            closed(1, item, "2026-12-22T12:00:00Z"), closed(2, item, base=pq.SITE_BRANCH), closed(3, "no rows"),
            closed(4, item, None), closed(5, item, "2026-12-01T10:00:00Z"), closed(6, item, base="claude/x"),
            closed(7, item), closed(8, item), closed(9, "Batch of: #7\nQueue rows from: #8\n"),
            closed(10, "Batch of: #1\n", None)], "2026-12-20T00:00:00Z")
        self.assertEqual([c["number"] for c in got], [2, 1])

    def test_members_are_drafts_only_while_a_batch_holds_them(self):
        self.assertEqual(pb.held_before(["Batch of: #1, #2, #3", "no batch"], ["Batch of: #3"]), {1, 2})
        calls = []
        real, pb.set_draft = pb.set_draft, lambda repo, n, draft: calls.append((n, draft)) or ""
        try:
            # 1 stays in the new batch, 4 joins it, 2 is left out, 5 is its author's draft
            pb.mark_drafts("o/r", [pr(1), pr(4)], {1, 2}, {1, 2, 5})
        finally:
            pb.set_draft = real
        self.assertEqual(calls, [(4, True), (2, False)])
        placed = pq.order_queue([pr(1, draft=True), pr(9, "Batch of: #1"), pr(5, draft=True)])
        self.assertEqual({p.number: p.state for p in placed}, {1: "WAIT", 9: "READY", 5: "BLOCKED"})

    def test_one_number_for_two_items_leaves_the_second_out(self):
        b, _ = self.join(self.lane(1, {pb.QUEUE_CSV: table(row(1), row(2), row(3, "x"))}),
                         self.lane(2, {pb.QUEUE_CSV: table(row(3, "y"), row(1), row(2))}))
        self.assertEqual([p.number for p in b.taken], [1])
        self.assertRegex(b.left[0][1], "DQ-0003")

    def test_bad_rows_are_reported_and_the_code_still_lands(self):
        b, wt = self.join(self.lane(1, {"b.txt": "b\n"}, "```dev-queue\nITEM,TITLE\nDQ-0099,x\n```"))
        self.assertEqual(len(b.taken), 1)
        self.assertIn("DQ-0099, which is not in the queue", b.rows[0])
        self.assertEqual((wt / pb.QUEUE_CSV).read_text(encoding="utf-8"), table(row(1), row(2)))


if __name__ == "__main__":
    unittest.main()
