#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: test
# owns: tests of github_export.py: trying again, and going on when one PR or file cannot be read
# project: project.x64base.runtime
# lane: AIF-190
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/test_github_export.py
# invoked_by: tools/checks/pr/Check-GITHUBEXPORT-Windows.ps1, manual
"""Asks GitHub nothing: subprocess.run is replaced by a made-up GitHub."""
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import github_export as ge  # noqa: E402


class Export(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.base = Path(t.name)
        self.trouble, self.calls, self.stamp = {}, [], "2026-12-29T01:00:00Z"
        ge._lost = 0.0
        for p in (mock.patch.object(ge.subprocess, "run", self.run_gh), mock.patch.object(ge.time, "sleep")):
            p.start()
            self.addCleanup(p.stop)

    def pull(self, n):
        return {"number": n, "title": f"PR {n}", "body": "why", "updated_at": self.stamp, "merged_at": self.stamp}

    def answer(self, url):
        if "/pulls?" in url:
            return [[self.pull(n) for n in (3, 2, 1)]]
        if "/releases?" in url:
            return [[{"id": 9, "tag_name": "v1", "published_at": self.stamp,
                      "assets": [{"id": 1, "name": "a.zip", "size": 4}, {"id": 2, "name": "b.zip", "size": 4}]}]]
        if "?" not in url:
            return self.pull(int(url.rsplit("/", 1)[1]))
        return [[{"id": 7}]]

    def run_gh(self, cmd, stdout, stderr, timeout):
        url = next(a for a in cmd if a.startswith("repos/"))
        self.calls.append(url)
        for part, answers in self.trouble.items():
            if part in url and answers:
                say = answers.pop(0)
                if say == "late":
                    raise subprocess.TimeoutExpired(cmd, timeout)
                stdout.write(b"half")
                return subprocess.CompletedProcess(cmd, 1, stderr=say.encode())
        stdout.write(b"file" if "/assets/" in url else json.dumps(self.answer(url)).encode())
        return subprocess.CompletedProcess(cmd, 0, stderr=b"")

    def export(self):
        with contextlib.redirect_stdout(io.StringIO()):
            rc = ge.main(["--out", str(self.base / "out"), "--cache", str(self.base / "cache"), "--repo", "o/r",
                          "--shipped-out", str(self.base / "feed")])
        root = self.base / "out/github"
        pulls = {int(p.stem): json.loads(p.read_text()) for p in (root / "o__r/pulls").glob("*.json")}
        return rc, json.loads((root / "shipped.json").read_text()), pulls

    def test_a_late_answer_is_asked_for_again(self):
        self.trouble = {"pulls/3/reviews": ["late", "gh: HTTP 504", "net/http: TLS handshake timeout"],
                        "assets/1": ["unexpected EOF"]}
        rc, index, pulls = self.export()
        self.assertEqual((rc, index["complete"], len(pulls)), (0, True, 3))
        self.assertEqual(pulls[3]["reviews"], [{"id": 7}])
        self.assertEqual((self.base / "out/github/o__r/releases/v1/assets/a.zip").read_bytes(), b"file")

    def test_one_lost_pr_does_not_take_the_others_with_it(self):
        self.trouble = {"pulls/3/reviews": ["late"] * 4}
        rc, index, pulls = self.export()
        self.assertEqual((rc, sorted(pulls), len(index["errors"])), (1, [1, 2, 3], 1))
        self.assertEqual((pulls[3]["pull"]["body"], pulls[3]["incomplete"]), ("why", True))
        self.assertEqual(sum(e["kind"] == "pr" for e in index["items"]), 3)
        rc, index, pulls = self.export()                    # the next night fetches it
        self.assertEqual((rc, "incomplete" in pulls[3]), (0, False))

    def test_the_copy_of_an_earlier_night_is_kept(self):
        self.export()
        self.stamp, self.trouble = "2026-12-30T01:00:00Z", {"pulls/3/reviews": ["late"] * 4}
        rc, _, pulls = self.export()
        self.assertEqual((rc, pulls[3]["pull"]["updated_at"], pulls[3]["reviews"]), (1, "2026-12-29T01:00:00Z", [{"id": 7}]))

    def test_one_lost_file_does_not_take_the_others_with_it(self):
        self.trouble = {"assets/1": ["late"] * 4}
        rc, index, _ = self.export()
        self.assertEqual((rc, [e["assets"] for e in index["items"] if e["kind"] == "release"]), (1, [1]))
        self.assertFalse(list((self.base / "cache").rglob("*.part")))

    def test_a_final_answer_is_not_asked_for_again(self):
        self.trouble = {"pulls/3/reviews": ["gh: Not Found (HTTP 404)"]}
        self.export()
        self.assertEqual(sum("pulls/3/reviews" in u for u in self.calls), 1)
        self.calls.clear()
        self.trouble = {"pulls/3/reviews": ["gh: API rate limit exceeded (HTTP 403)"]}
        self.stamp = "2026-12-30T01:00:00Z"
        self.assertEqual(self.export()[0], 0)

    def test_a_lost_list_keeps_what_is_there(self):
        self.export()
        feed = self.base / "feed/shipped_latest.json"
        self.trouble = {"pulls?state": ["late"] * 4}
        rc, _, pulls = self.export()
        self.assertEqual((rc, sorted(pulls), len(json.loads(feed.read_text())["items"])), (1, [1, 2, 3], 4))
        before, self.trouble = feed.read_bytes(), {"releases?": ["late"] * 4}
        rc, index, _ = self.export()
        self.assertEqual((rc, len(index["items"]), feed.read_bytes()), (1, 3, before))

    def test_a_dead_github_does_not_hold_the_backup_all_night(self):
        self.export()
        self.stamp, self.trouble = "2026-12-30T01:00:00Z", {f"pulls/{n}": ["late"] * 4 for n in (1, 2, 3)}
        self.calls.clear()
        with mock.patch.object(ge, "PATIENCE", 80):
            rc, index, pulls = self.export()
        self.assertEqual((rc, len(pulls), sum("pulls/2" in u or "pulls/1" in u for u in self.calls)), (1, 3, 0))


if __name__ == "__main__":
    unittest.main()
