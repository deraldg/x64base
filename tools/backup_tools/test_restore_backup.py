#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: test
# owns: tests of restore_backup.py and backup_heartbeat.py on a small made-up backup
# project: project.x64base.runtime
# lane: AIF-190
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/test_restore_backup.py
# invoked_by: tools/checks/pr/Check-RESTORE-Windows.ps1, manual
"""Works in a temporary folder and touches no real backup. The engine test runs when an
engine is found (X64BASE_ENGINE, or the one in dottalkpp/bin)."""
import datetime as dt
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import backup_heartbeat as hb  # noqa: E402
import restore_backup as rb  # noqa: E402

STAMP = "20261225-210004"
NOW = dt.datetime(2026, 12, 26, 6, 0)


def dbf(records: int) -> bytes:
    """A dBASE III table with one C(4) field."""
    head = bytes([3, 126, 12, 25]) + records.to_bytes(4, "little") + (65).to_bytes(2, "little") + (5).to_bytes(2, "little")
    field = b"NAME".ljust(11, b"\0") + b"C" + bytes(4) + bytes([4, 0]) + bytes(14)
    return head + bytes(20) + field + b"\r" + b" abcd" * records + b"\x1a"


class Restore(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.addCleanup(self._t.cleanup)
        self.base = Path(self._t.name).resolve()
        self.root, self.live = self.base / "backups", self.base / "live"
        self.live.mkdir()
        self.run = self.make(STAMP)

    def git(self, *a):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@localhost", *a],
                              check=True, capture_output=True, text=True).stdout.strip()

    def make(self, stamp, whole=True):
        run = self.root / stamp
        run.mkdir(parents=True)
        src = self.base / f"src-{stamp}"
        self.git("init", "-q", "-b", "development", str(src))
        (src / "README.md").write_text("in git")
        self.git("-C", str(src), "add", ".")
        self.git("-C", str(src), "commit", "-qm", "one")
        head = self.git("-C", str(src), "rev-parse", "HEAD")
        self.git("-C", str(src), "update-ref", f"refs/snapshots/ccode/{stamp}", head)
        self.git("-C", str(src), "bundle", "create", str(run / "git-ccode.bundle"), "--all")
        with zipfile.ZipFile(run / "data.zip", "w", zipfile.ZIP_DEFLATED) as z:
            for i, t in enumerate(rb.ALWAYS_READ):
                z.writestr(t, dbf(5 + i))
            z.writestr("metadata/bbs/SYSPOST.dbt", b"memo")
            z.writestr("metadata/bbs/SYSPOSTS.txt", b"another name")
            z.writestr("dbf/SMALL.dbf", dbf(3))
        with zipfile.ZipFile(run / "essential.zip", "w") as z:
            z.writestr("notes/kept.txt", "not in git")
        if whole:
            arts = [{"name": f.name, "bytes": f.stat().st_size, "sha256": hashlib.sha256(f.read_bytes()).hexdigest().upper()}
                    for f in sorted(run.iterdir())]
            (run / "MANIFEST.json").write_text(json.dumps(
                {"stamp": stamp, "artifacts": arts, "repos": [{"worktree": "ccode", "head": head}]}), encoding="utf-8-sig")
        return run

    def test_pick_skips_a_cut_off_run(self):
        self.make("20261226-210004", whole=False)
        self.assertEqual(rb.pick(self.root, None).name, STAMP)
        with self.assertRaises(rb.RestoreError):
            rb.pick(self.root, "20261226-210004")

    def test_a_table_comes_with_its_memo_and_no_other_file(self):
        to = self.base / "out"
        n = rb.get(self.run, "dottalkpp\\data\\metadata\\bbs\\syspost.dbf", rb.safe_target(to, [self.live]))
        self.assertEqual(n, 2)
        got = sorted(p.name for p in to.rglob("*") if p.is_file())
        self.assertEqual(got, ["SYSPOST.dbf", "SYSPOST.dbt"])
        self.assertEqual((to / "dottalkpp/data/metadata/bbs/SYSPOST.dbf").read_bytes(), dbf(5))

    def test_the_data_folder_is_known_with_the_separator_of_windows(self):
        # The path inside a backup always has "/", whatever the machine uses (2026-12-28).
        for sep in "/", "\\":
            with self.subTest(sep=sep), mock.patch.object(rb.live_links.os, "sep", sep):
                to = self.base / f"sep{ord(sep)}"
                self.assertEqual(rb.get(self.run, "DotTalkpp/Data/metadata/bbs/SYSPOST.dbf", to), 2)
                self.assertTrue((to / "dottalkpp/data/metadata/bbs/SYSPOST.dbf").is_file())

    def test_a_folder_and_a_file_outside_the_data(self):
        self.assertEqual(rb.get(self.run, "dottalkpp/data/metadata", self.base / "a"), 5)
        self.assertEqual(rb.get(self.run, "notes/kept.txt", self.base / "b"), 1)
        with self.assertRaises(rb.RestoreError):
            rb.get(self.run, "notes/never.txt", self.base / "c")
        with self.assertRaises(rb.RestoreError):
            rb.get(self.run, "../notes", self.base / "c")

    def test_never_over_live_files(self):
        full = self.base / "full"
        full.mkdir()
        (full / "x").write_text("x")
        for to in (self.live, self.live / "new", self.base, full):
            with self.assertRaises(rb.RestoreError, msg=str(to)):
                rb.safe_target(to, [self.live])

    @unittest.skipIf(os.name == "nt", "the junction case is in test_live_links.py")
    def test_a_link_into_live_is_refused(self):
        (self.base / "door").symlink_to(self.live)          # live-link-ok: a made-up tree
        with self.assertRaises(rb.RestoreError):
            rb.safe_target(self.base / "door" / "new", [self.live])

    def test_damage_is_found_before_anything_is_written(self):
        b = bytearray((self.run / "data.zip").read_bytes())
        b[40] ^= 1
        (self.run / "data.zip").write_bytes(b)
        with self.assertRaisesRegex(rb.RestoreError, "damaged"):
            rb.get(self.run, "dottalkpp/data", self.base / "out")
        self.assertFalse((self.base / "out").exists())

    def test_everything(self):
        to = self.base / "all"
        rb.restore_all(self.run, to, say=lambda *_: None)
        self.assertEqual((to / "ccode/README.md").read_text(), "in git")
        self.assertEqual((to / "ccode/notes/kept.txt").read_text(), "not in git")
        self.assertTrue((to / "ccode/dottalkpp/data/dbf/SMALL.dbf").is_file())
        self.assertIn(f"refs/backup/snapshots/ccode/{STAMP}", self.git("-C", str(to / "ccode"), "for-each-ref"))

    def monthly(self, exe, **kw):
        told = []
        res = rb.check(self.root, self.base / "work", exe, kw.pop("now", NOW), told.append, [self.live])
        self.assertEqual(list((self.base / "work").iterdir()), [], "the test left its folder behind")
        return res, told

    @unittest.skipUnless(rb.find_engine().is_file(), "no engine here")
    def test_monthly_with_the_engine(self):
        (verdict, metric, summary, finds), told = self.monthly(rb.find_engine())
        self.assertEqual((verdict, finds), ("OK", []), summary)
        self.assertEqual((metric, told), (4.0, ["restore_test_utc"]))

    @unittest.skipUnless(rb.find_engine().is_file(), "no engine here")
    def test_monthly_finds_a_short_table_and_an_old_backup(self):
        real = rb.header_count
        rb.header_count = lambda p: 99 if p.name == "SYSPOST.dbf" else real(p)
        self.addCleanup(setattr, rb, "header_count", real)
        (verdict, _, _, finds), told = self.monthly(rb.find_engine(), now=NOW + dt.timedelta(days=9))
        self.assertEqual(verdict, "FAIL")
        self.assertEqual({f["key"].split(":")[1] for f in finds}, {"stale", "table-SYSPOST"})
        self.assertEqual(told, [], "a failed test must not look like a good one outside")


class Heartbeat(unittest.TestCase):
    def test_steps_are_kept_and_the_branch_has_one_commit(self):
        with tempfile.TemporaryDirectory() as d:
            url = str(Path(d) / "far.git")
            subprocess.run(["git", "init", "-q", "--bare", url], check=True)
            at = dt.datetime(2026, 12, 28, 5, 25, tzinfo=dt.timezone.utc)
            hb.send("whole_run_utc", at, url)
            hb.send("restore_test_utc", at, url)
            text = hb.git(url, "show", "heartbeat:heartbeat.json")
            self.assertEqual(json.loads(text), {"whole_run_utc": "2026-12-28T05:25:00Z",
                                                "restore_test_utc": "2026-12-28T05:25:00Z"})
            self.assertEqual(hb.git(url, "rev-list", "--count", "heartbeat"), "1")

    def test_nowhere_to_send(self):
        self.assertEqual(hb.main(["whole_run_utc", "--url", str(Path(tempfile.gettempdir()) / "no-such-repo.git")]), 1)


if __name__ == "__main__":
    unittest.main()
