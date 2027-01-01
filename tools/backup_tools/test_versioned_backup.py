#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: test
# owns: tests of versioned_backup.py with the real restic, on small made-up folders
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/test_versioned_backup.py
# invoked_by: tools/checks/pr/Check-VERSIONED-Windows.ps1, manual
"""Works in a temporary folder with a password of its own. Touches no real store, no
Credential Manager entry, sends no email and no heartbeat."""
import contextlib
import datetime as dt
import io
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import versioned_backup as vb  # noqa: E402
from restore_backup import RestoreError  # noqa: E402


@unittest.skipUnless(shutil.which("restic"), "restic is not installed")
class Versioned(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """Set up once and copied for each test: restic takes about a second to open a store."""
        t = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        cls.addClassCleanup(t.cleanup)
        cls.b, cls.kept = Path(t.name).resolve() / "now", Path(t.name).resolve() / "kept"
        env = {"X64BASE_BACKUP_PASSWORD": "a password for tests only", "X64BASE_BACKUP_HOME": str(cls.b / "home"),
               "RESTIC_CACHE_DIR": str(cls.b / "cache")}
        patch = mock.patch.dict(os.environ, env)
        patch.start()
        cls.addClassCleanup(patch.stop)
        cls.data = cls.b / "live" / "dottalkpp" / "data"
        cls.put("SYSPOST.dbf", "one")
        cls.put("SYSPOST.dbt", "memo")
        cls.put("SYSPOSTS.dbf", "another")
        for i in range(8):
            cls.put(f"many/T{i}.dbf", str(i))
        cls.put("lmdb/data.mdb", "made again")
        cls.put("m365/token.json", "secret")
        cls.put("x64base/lti/tool_private.pem", "secret")
        cls.put("x64base/lti/flask_secret", "secret")
        cls.put("tmp/run.log", "log")
        cls.c = {"store": str(cls.b / "store"), "copies": [str(cls.b / "copy1"), str(cls.b / "copy2")],
                 "offline": str(cls.b / "stick"), "folders": [str(cls.b / "live")], "watched": [str(cls.data)],
                 "watched_not": [str(cls.data / "tmp")]}
        with contextlib.redirect_stdout(io.StringIO()):
            vb.setup(lambda: cls.c)
            vb.hourly(cls.c)
        cls.b.rename(cls.kept)

    def setUp(self):
        shutil.copytree(self.kept, self.b)
        self.addCleanup(shutil.rmtree, self.b, onexc=lambda f, p, _: (os.chmod(p, 0o700), f(p)))
        self.mail, self.beats = [], []
        for name, fake in {"alert": lambda s, b: self.mail.append((s, b)), "beat": lambda k, at: self.beats.append(k),
                           "VANISHED": 5, "LOW_SPACE": 0}.items():
            p = mock.patch.object(vb, name, fake)
            p.start()
            self.addCleanup(p.stop)

    @classmethod
    def put(cls, name, text):
        p = cls.data / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def quiet(self, f, *a, **k):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            f(*a, **k)
        return out.getvalue()

    def back(self, what, name="out", at="latest", store=None):
        to = self.b / name
        self.quiet(vb.restore, self.c, self.data / what, to, at, store)
        return {p.relative_to(to).as_posix(): p.read_text() for p in to.rglob("*") if p.is_file()}

    def test_a_table_comes_back_as_it_was_in_each_copy(self):
        self.put("SYSPOST.dbf", "two")
        self.quiet(vb.hourly, self.c)
        first = min(vb.snapshots(self.c["store"]), key=vb.when)["id"]
        self.assertEqual(self.back("SYSPOST.dbf"), {"SYSPOST.dbf": "two", "SYSPOST.dbt": "memo"})
        self.assertEqual(self.back("syspost.dbf", "old", first), {"SYSPOST.dbf": "one", "SYSPOST.dbt": "memo"})
        self.assertEqual(self.mail, [])

    def test_secrets_and_things_made_again_are_left_out(self):
        listing = vb.restic(self.c["store"], "ls", "latest").stdout
        self.assertIn("many/T0.dbf", listing)
        self.assertIn("tmp/run.log", listing)
        for never in ("token.json", "tool_private.pem", "flask_secret", "data.mdb"):
            self.assertNotIn(never, listing)

    def test_never_over_live_files(self):
        with self.assertRaises(RestoreError):
            vb.restore(self.c, self.data / "SYSPOST.dbf", self.data / "new", "latest", None)

    def test_a_folder_that_is_not_in_the_copy(self):
        with self.assertRaises(vb.BackupError):
            self.back("SYSNEVER.dbf")

    def test_vanished_files_are_reported_and_hold_the_old_copies(self):
        shutil.rmtree(self.data / "many")
        self.quiet(vb.hourly, self.c)
        self.assertEqual([s for s, _ in self.mail], ["Many files vanished from the live data"])
        self.assertIn("8 files", self.mail[0][1])
        self.assertIn("nothing dropped", self.quiet(vb.nightly, self.c))
        self.quiet(vb.main, ["release"])
        self.assertNotIn("nothing dropped", self.quiet(vb.nightly, self.c))

    def test_a_nearly_full_drive_is_reported_and_the_copy_is_still_made(self):
        with mock.patch.object(vb, "LOW_SPACE", 1e18):
            self.quiet(vb.hourly, self.c)
        self.assertEqual([s for s, _ in self.mail], ["A drive that holds backups is nearly full"])
        self.assertIn("GB free", self.mail[0][1])
        self.assertEqual(len(vb.snapshots(self.c["store"])), 2)

    def test_nightly_reaches_every_place(self):
        self.quiet(vb.nightly, self.c)
        self.assertEqual(self.beats, ["versioned_utc"])
        for i, s in enumerate(self.c["copies"]):
            self.assertEqual(self.back("SYSPOST.dbf", f"o{i}", store=s)["SYSPOST.dbf"], "one")

    def test_the_projects_files_are_fetched_and_trouble_there_stops_nothing(self):
        old = dt.datetime.now(dt.timezone.utc) - dt.timedelta(days=11)
        c = {**self.c, "copies": []}
        with mock.patch.object(vb.project_files, "load", lambda: {"to": "x"}):
            with mock.patch.object(vb.project_files, "fetch", lambda: (1, old)):
                self.assertIn("1 new packs", self.quiet(vb.nightly, c))
            with mock.patch.object(vb.project_files, "fetch", side_effect=vb.project_files.PackError("no net")):
                self.quiet(vb.nightly, c)
        self.assertEqual([s for s, _ in self.mail], ["The project has stopped sending its files",
                                                     "The project's files could not be fetched"])
        self.assertEqual(self.beats, ["versioned_utc"] * 2)

    def test_a_missing_place_does_not_stop_the_others_and_is_not_called_done(self):
        shutil.rmtree(self.c["copies"][0])
        with self.assertRaisesRegex(vb.BackupError, "copy1"):
            self.quiet(vb.nightly, self.c)
        self.assertEqual(len(vb.snapshots(self.c["copies"][1])), 1)
        self.assertEqual(self.beats, [])
        self.assertFalse(Path(self.c["copies"][0]).exists(), "a drive that is not there must not get a new folder")

    def test_damage_in_a_store_is_found(self):
        self.quiet(vb.nightly, self.c)
        pack = max((p for p in (Path(self.c["copies"][0]) / "data").rglob("*") if p.is_file()), key=lambda p: p.stat().st_size)
        os.chmod(pack, 0o600)
        pack.write_bytes(pack.read_bytes()[:-1])
        with self.assertRaises(vb.BackupError):
            self.quiet(vb.nightly, self.c)

    def test_thumb_drive_first_by_hand_then_by_itself_when_due(self):
        with self.assertRaises(vb.BackupError):
            vb.offline(self.c)
        self.quiet(vb.offline, self.c, first=True)
        self.assertEqual(self.beats, ["offline_utc"])
        self.quiet(vb.hourly, self.c)
        self.assertEqual(self.beats, ["offline_utc"], "not due yet")
        with mock.patch.object(vb, "OFFLINE_DAYS", -1):
            self.quiet(vb.hourly, self.c)
        self.assertEqual(self.beats, ["offline_utc", "offline_utc"])
        newest = [max(map(vb.when, vb.snapshots(self.c[s]))) for s in ("store", "offline")]
        self.assertEqual(newest[0], newest[1])

    def test_a_drive_with_other_files_on_it_is_left_alone(self):
        stick = Path(self.c["offline"])
        stick.mkdir()
        (stick / "code.zip").write_text("mine")
        with self.assertRaisesRegex(vb.BackupError, "not empty"):
            self.quiet(vb.offline, self.c, first=True)
        self.assertEqual([p.name for p in stick.iterdir()], ["code.zip"])

    def test_adding_a_folder(self):
        more = self.b / "papers"
        more.mkdir()
        (more / "a.txt").write_text("a")
        self.quiet(vb.add, vb.config(), more)
        self.quiet(vb.add, vb.config(), more)
        c = vb.config()
        self.assertEqual(c["folders"], [str(self.b / "live"), str(more)])
        self.quiet(vb.hourly, c)
        self.assertIn("papers/a.txt", vb.restic(c["store"], "ls", "latest").stdout)
        self.assertEqual(self.mail, [])

    def test_only_the_files_directly_in_a_folder(self):
        more = self.b / "code"
        (more / "below").mkdir(parents=True)
        for name in ("start.ps1", "BBS_smoke.ps1", "my.token", "below/big.txt"):
            (more / name).write_text(name)
        self.quiet(vb.main, ["add", "--files-only", str(more)])
        self.quiet(vb.main, ["add", "--files-only", str(more)])
        c = vb.config()
        self.assertEqual((c["folders"], c["loose"]), ([str(self.b / "live")], [str(more)]))
        self.quiet(vb.hourly, c)
        (more / "new.vbs").write_text("made later")
        said = self.quiet(vb.hourly, c)
        self.assertIn(" 1 new, 0 changed", said, "one more file must not make restic read everything as new")
        listing = vb.restic(c["store"], "ls", "latest").stdout
        self.assertIn("code/start.ps1", listing)
        self.assertIn("code/new.vbs", listing)
        self.assertNotIn("below", listing)
        for never in ("smoke", "my.token"):
            self.assertNotIn(never, listing)
        self.assertEqual(self.mail, [])


if __name__ == "__main__":
    unittest.main()
