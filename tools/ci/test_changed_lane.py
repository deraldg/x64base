# @dottalk.file v1
# subsystem: ci
# layer: test
# owns: unit tests for tools/ci/changed_lane.py (no network; git only in a scratch repository)
# project: project.x64base.runtime
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: python3 tools/ci/test_changed_lane.py
# invoked_by: .github/workflows/ci.yml (repository-policy job)
from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import changed_lane as cl  # noqa: E402

NOW = datetime(2026, 12, 23, 5, 0, tzinfo=timezone.utc)
PAPER = [("docs/a.md", True)]
CODE = [("docs/a.md", True), ("src/a.cpp", True)]


class SafeList(unittest.TestCase):
    def test_papers(self):
        for p in ("README.md", "docs/manuals/user/duckdb.md", "docs/a/b.png", "labtalk/diagrams/x.mmd",
                  "coordination/DEV_QUEUE.csv", "coordination/OPEN_ITEMS.md",
                  "coordination/aif/AIF-212.claim", "labtalk/registries/projects.yaml",
                  "labtalk/registries/proofs.d/a.yaml", "docs/x.csv",
                  "tools/fullstack_docs/website_section_matrix_v1.csv",
                  "tools/manualgen/manual_assembly_manifest.yaml", "labtalk/proofs/runs/a.txt"):
            self.assertTrue(cl.is_paper(p), p)

    def test_everything_else_builds(self):
        for p in ("src/a.cpp", "src/README.md", "tools/x.py", "docs/tool.py", "docs/x.ps1", "tools/recipes/recipes.csv",
                  "docs/contracts/X64BASE_XWP_V1_VECTORS.txt", "dottalkpp/data/help/a.md",
                  "dottalkpp/data/x.dbf", "coordination/OTHER.csv", "labtalk/registries/dogfood_tables.csv",
                  "labtalk/registries/schema_catalog_v1.json", ".github/workflows/ci.yml", "CMakeLists.txt", "LICENSE", "vcpkg.json", "docs/x.unknown",
                  "docs/a:b.md", "docs/a\\b.md", "docs/a.md\n", "docs/x.md/y.cpp"):
            self.assertFalse(cl.is_paper(p), p)

    def test_boat_company(self):
        top = "dottalkpp/data/systems/oregon_rain_forest/"
        for p in ("README.md", "scripts/orf_books.py", "scripts/run_orf.ps1", "recorded/oracle_report.txt",
                  "recorded/s4style_contract.json", "catalog/catalog.css", "catalog/catalog.yaml",
                  "catalog/images/cover.jpg", "catalog/fonts/a.woff2", "diagrams/index.html"):
            self.assertTrue(cl.is_paper(top + p), p)
        for p in (".gitignore", "data/a.dbf", "a.cpp", "a.exe", "scripts/CMakeLists.cmake"):
            self.assertFalse(cl.is_paper(top + p), p)
        for p in ("dottalkpp/data/systems/s4style_erp/scripts/a.py", "dottalkpp/data/systems/README.md",
                  "dottalkpp/data/systems/oregon_rain_forest_2/a.py", "x/" + top + "a.py"):
            self.assertFalse(cl.is_paper(p), p)

    def test_company_kit(self):
        top = "dottalkpp/data/systems/company_kit/"
        for p in ("README.md", "pictures/about.md"):
            self.assertTrue(cl.is_paper(top + p), p)
        # Cascade V2's tests run the scripts, so a change to one needs them.
        for p in ("workdays.py", "steps.py", "pictures/render.py", "a.dbf", "a.cpp", "a.ps1", ".gitignore", "tmp/a.py", "pictures/LMDB/a.py"):
            self.assertFalse(cl.is_paper(top + p), p)
        self.assertFalse(cl.is_paper("dottalkpp/data/systems/company_kit_2/a.py"))

    def test_boat_company_files_the_package_refuses(self):
        """A folder or file type the packaging tests refuse must still get the builds."""
        path = Path(__file__).resolve().parents[1] / "packaging" / "build_product_inventory.py"
        spec = importlib.util.spec_from_file_location("build_product_inventory", path)
        inventory = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(inventory)
        top = "dottalkpp/data/systems/oregon_rain_forest/"
        names = [f"{d}/{part}/a.py" for d in ("scripts", "a/b") for part in inventory.FORBIDDEN_PARTS]
        names += [f"{part.upper()}/a.py" for part in inventory.FORBIDDEN_PARTS]
        names += [f"a{suffix}" for suffix in inventory.FORBIDDEN_SUFFIXES] + ["x.cdx.d/a.json"]
        for p in names:
            self.assertIsNotNone(inventory.forbidden_reason(top + p), p)
            self.assertFalse(cl.is_paper(top + p), p)

    def test_judge(self):
        self.assertFalse(cl.judge(PAPER)[0])
        self.assertTrue(cl.judge(CODE)[0])
        self.assertTrue(cl.judge([])[0])
        self.assertTrue(cl.judge([("docs/a.md", False)])[0], "a symlink is not a paper")


class RealGit(unittest.TestCase):
    def test_diff_sees_moves_and_links(self):
        with tempfile.TemporaryDirectory() as tmp:
            def git(*a):
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", *a],
                               cwd=tmp, check=True, capture_output=True)

            root = Path(tmp)
            (root / "docs").mkdir()
            (root / "src").mkdir()
            (root / "src/a.md").write_text("same text\n" * 20)
            git("init", "-q")
            git("add", ".")
            git("commit", "-qm", "1")
            git("mv", "src/a.md", "docs/a.md")
            git("commit", "-qm", "2")
            old = os.getcwd()
            os.chdir(tmp)
            try:
                self.assertEqual(sorted(cl.changed("HEAD^1")), [("docs/a.md", True), ("src/a.md", True)])
                self.assertTrue(cl.judge(cl.changed("HEAD^1"))[0], "a move out of src/ must build")
                (root / "docs/b.md").write_text("b\n")
                git("add", ".")
                git("commit", "-qm", "3")
                self.assertFalse(cl.judge(cl.changed("HEAD^1"))[0])
            finally:
                os.chdir(old)

    def test_link_mode(self):
        raw = ":000000 120000 0000000 1234567 A\0docs/l.md\0:100644 100644 1 2 M\0docs/a.md\0"
        self.assertEqual(cl.parse_raw(raw), [("docs/l.md", False), ("docs/a.md", True)])


class Decide(unittest.TestCase):
    def go(self, env, changes=PAPER, runs=(), built=lambda repo, i: True):
        self.bases = []

        def changed(base):
            self.bases.append(base)
            return changes

        with mock.patch.object(cl, "changed", changed), mock.patch.object(cl, "built", built), \
             mock.patch.object(cl, "green_runs", lambda *a: list(runs)), mock.patch.object(cl, "run"):
            return cl.decide(env, NOW)[0]

    PR = {"GITHUB_EVENT_NAME": "pull_request", "GITHUB_BASE_REF": "development"}
    PUSH = {"GITHUB_EVENT_NAME": "push", "GITHUB_REF": "refs/heads/development", "GITHUB_REPOSITORY": "o/r",
            "GITHUB_WORKFLOW_REF": "o/r/.github/workflows/ci.yml@refs/heads/development"}

    @staticmethod
    def green(run_id, hours, sha):
        return {"id": run_id, "head_sha": sha, "created_at": (NOW - timedelta(hours=hours)).strftime("%Y-%m-%dT%H:%M:%SZ")}

    def test_pull_request(self):
        self.assertFalse(self.go(self.PR))
        self.assertTrue(self.go(self.PR, CODE))

    def test_main_tags_and_manual_runs_always_build(self):
        self.assertTrue(self.go({**self.PR, "GITHUB_BASE_REF": "main"}))
        self.assertTrue(self.go({**self.PUSH, "GITHUB_REF": "refs/heads/main"}))
        self.assertTrue(self.go({**self.PUSH, "GITHUB_REF": "refs/tags/development"}))
        self.assertTrue(self.go({**self.PUSH, "GITHUB_EVENT_NAME": "workflow_dispatch"}))
        self.assertTrue(self.go({}))

    def test_push_compares_with_the_last_green_run(self):
        runs = [self.green(2, 1, "new"), self.green(1, 5, "old")]
        self.assertFalse(self.go(self.PUSH, runs=runs))
        self.assertEqual(self.bases, ["new"])
        self.assertTrue(self.go(self.PUSH, CODE, runs))

    def test_push_builds_once_a_day(self):
        runs = [self.green(2, 1, "new"), self.green(1, 30, "old")]
        only_old_built = lambda repo, i: i == 1  # noqa: E731
        self.assertTrue(self.go(self.PUSH, runs=runs, built=only_old_built))
        self.assertTrue(self.go(self.PUSH, runs=[]))

    def test_a_failure_means_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            with mock.patch.dict(os.environ, {**self.PR, "GITHUB_OUTPUT": str(out), "GITHUB_STEP_SUMMARY": ""}), \
                 mock.patch.object(cl, "changed", side_effect=OSError("no git")), mock.patch("builtins.print"):
                self.assertEqual(cl.main(), 0)
            self.assertEqual(out.read_text(), "build=true\n")


if __name__ == "__main__":
    unittest.main()
