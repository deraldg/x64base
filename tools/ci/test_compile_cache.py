# @dottalk.file v1
# subsystem: ci
# layer: test
# owns: unit tests for tools/ci/compile_cache.py (no network, no ccache)
# project: project.x64base.runtime
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: python3 tools/ci/test_compile_cache.py
# invoked_by: .github/workflows/ci.yml (repository-policy job)
from __future__ import annotations

import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compile_cache as cc  # noqa: E402

NOW = datetime(2026, 12, 31, 5, 0, tzinfo=timezone.utc)
JOB = {"RUNNER_OS": "Windows", "GITHUB_JOB": "build-msvc", "GITHUB_RUN_ID": "7", "GITHUB_RUN_ATTEMPT": "2"}
PUSH = JOB | {"GITHUB_EVENT_NAME": "push", "GITHUB_REF": "refs/heads/development"}
PULL = JOB | {"GITHUB_EVENT_NAME": "pull_request", "GITHUB_BASE_REF": "development"}


class CompileCache(unittest.TestCase):
    def test_who_uses_it(self):
        self.assertTrue(cc.wanted(PUSH))
        self.assertTrue(cc.wanted(PULL))
        self.assertFalse(cc.wanted(PUSH | {"GITHUB_REF": "refs/heads/main"}))
        self.assertFalse(cc.wanted(PULL | {"GITHUB_BASE_REF": "main"}))
        self.assertFalse(cc.wanted({}))

    def test_development_starts_each_day_with_nothing(self):
        yesterday, _ = cc.keys(PUSH, "abc", NOW.replace(day=30))
        today, restore = cc.keys(PUSH, "abc", NOW)
        self.assertFalse(yesterday.startswith(restore))
        self.assertTrue(today.startswith(restore))

    def test_a_pull_request_takes_the_newest(self):
        yesterday, _ = cc.keys(PUSH, "abc", NOW.replace(day=30))
        _, restore = cc.keys(PULL, "abc", NOW)
        self.assertTrue(yesterday.startswith(restore))

    def test_another_compiler_or_job_shares_nothing(self):
        saved, _ = cc.keys(PUSH, "abc", NOW)
        self.assertFalse(saved.startswith(cc.keys(PULL, "abd", NOW)[1]))
        self.assertFalse(saved.startswith(cc.keys(PULL | {"GITHUB_JOB": "windows-core"}, "abc", NOW)[1]))

    def test_fingerprint_reads_every_part(self):
        with tempfile.TemporaryDirectory() as d:
            files = [Path(d) / n for n in ("cl.exe", "c2.dll")]
            for f in files:
                f.write_bytes(b"1")
            before = cc.fingerprint(files)
            self.assertEqual(before, cc.fingerprint(files))
            files[1].write_bytes(b"2")
            self.assertNotEqual(before, cc.fingerprint(files))

    def test_counts(self):
        self.assertEqual(cc.share_compiled(
            "cache_miss\t3\ndirect_cache_hit\t90\npreprocessed_cache_hit\t7\nmax_cache_size_kibibyte\t5\n"),
            (3, 100))
        self.assertEqual(cc.share_compiled(""), (0, 0))


if __name__ == "__main__":
    unittest.main()
