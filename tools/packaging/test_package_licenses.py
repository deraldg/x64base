#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: packaging
# layer: test
# owns: tests of package_licenses.py over a made-up vcpkg tree
# project: project.x64base.runtime
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: python tools/packaging/test_package_licenses.py
# invoked_by: ctest package_licenses_test, .github/workflows/ci.yml
from __future__ import annotations

import contextlib
import hashlib
import io
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import package_licenses  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TRIPLET = "x64-windows"


class PackageLicenses(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="package-licenses-"))
        self.addCleanup(shutil.rmtree, self.tmp)
        self.vcpkg = self.tmp / "installed"
        self.package = self.tmp / "package"
        (self.package / "bin").mkdir(parents=True)
        shutil.copyfile(ROOT / "LICENSE", self.package / "LICENSE")
        self.port("lmdb", b"LMDB text\r\n\xa9 " + b"x" * 500, dll="lmdb.dll")
        self.port("sqlite3", b"SQLite is in the Public Domain.\n", dll="sqlite3.dll")
        self.port("pcre2", b"Please see the file LICENCE\n", dll="pcre2-16.dll")
        self.port("vcpkg-cmake", b"helper")
        self.port("pkgconf", b"tool", dll="pkgconf-7.dll")

    def port(self, name: str, text: bytes | None, dll: str = "") -> None:
        info = self.vcpkg / "vcpkg" / "info"
        info.mkdir(parents=True, exist_ok=True)
        (info / f"{name}_1.0_{TRIPLET}.list").write_text(
            f"{TRIPLET}/\n" + (f"{TRIPLET}/bin/{dll}\n" if dll else ""), encoding="utf-8")
        if text is not None:
            share = self.vcpkg / TRIPLET / "share" / name
            share.mkdir(parents=True)
            (share / "copyright").write_bytes(text)

    def run_tool(self, mode: str) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = package_licenses.main([
                mode, "--root", str(ROOT), "--vcpkg", str(self.vcpkg), "--triplet", TRIPLET,
                "--package", str(self.package), "--duckdb-header"])
        return code, out.getvalue()

    def test_texts_are_unchanged_and_complete(self) -> None:
        self.assertEqual(self.run_tool("collect")[0], 0)
        licenses = self.package / "licenses"
        self.assertEqual({p.name for p in licenses.iterdir()},
                         {"lmdb.txt", "sqlite3.txt", "pcre2.txt", "duckdb.txt"})
        self.assertEqual((licenses / "lmdb.txt").read_bytes(),
                         (self.vcpkg / TRIPLET / "share/lmdb/copyright").read_bytes())
        self.assertIn(b"University of Cambridge", (licenses / "pcre2.txt").read_bytes())
        (self.package / "bin" / "lmdb.dll").touch()
        self.assertEqual(self.run_tool("check")[0], 0)

    def test_unknown_port_stops(self) -> None:
        self.port("surprise", b"y" * 500)
        code, out = self.run_tool("collect")
        self.assertEqual(code, 1)
        self.assertIn("surprise", out)

    def test_missing_and_pointer_texts_stop(self) -> None:
        self.port("zlib", None)
        self.assertEqual(self.run_tool("collect")[0], 1)
        share = self.vcpkg / TRIPLET / "share" / "zlib"
        share.mkdir()
        (share / "copyright").write_text("See the web site.")
        code, out = self.run_tool("collect")
        self.assertEqual(code, 1)
        self.assertIn("too short", out)

    def test_check_finds_a_bad_package(self) -> None:
        self.run_tool("collect")
        (self.package / "licenses" / "lmdb.txt").write_text("edited")
        (self.package / "LICENSE").unlink()
        (self.package / "bin" / "mystery.dll").touch()
        (self.package / "bin" / "pkgconf-7.dll").touch()
        code, out = self.run_tool("check")
        self.assertEqual(code, 1)
        for part in ("licenses/lmdb.txt", "LICENSE is missing", "mystery.dll", "pkgconf-7.dll"):
            self.assertIn(part, out)

    def test_kept_texts_match_their_recorded_hash(self) -> None:
        folder = ROOT / "config" / "package" / "licenses"
        rows = dict(re.findall(r"^\| `([^`]+)` \|.*\| `([0-9a-f]{64})` \|$",
                               (folder / "README.md").read_text(encoding="utf-8"), re.M))
        self.assertEqual(set(rows), {p.name for p in folder.glob("*.txt")})
        for name, digest in rows.items():
            self.assertEqual(hashlib.sha256((folder / name).read_bytes()).hexdigest(), digest)


if __name__ == "__main__":
    unittest.main()
