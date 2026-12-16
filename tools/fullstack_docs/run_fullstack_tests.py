#!/usr/bin/env python3
"""Run the tools/fullstack_docs test suite and report ONE verdict line.

WHY THIS EXISTS
---------------
The suite was invoked by NOTHING. Measured 2026-09-25: 26 files, 104 tests, in no
gate, and SEVEN of them had been erroring since 2026-09-13 -- in the
harvest-promotion code that same run used to promote the canonical harvest. The
promotion was independently verified by its own ledgers and by E5 reaching 14/14,
so the result stood; the test suite contributed nothing to that confidence and
could not have.

    Coverage is what a gate runs. A test file no gate invokes measures only that
    somebody once cared.

Measured again 2026-11-14: the 7 errors are fixed and the suite is 172 tests, all
green. So the prerequisite is met and the wiring is what remains -- in that order,
deliberately, because wiring in a RED suite gets the wiring reverted.

`unittest discover` is not a script, and prepush_gate.py's `_run_portal_check`
runs a script. This is that script, and it is deliberately thin: discovery,
a verdict, an exit code.

EXIT CODES
----------
    0   every test passed, or the suite is absent (see below)
    2   at least one failure or error

A MISSING suite exits 0, matching `_run_portal_check`'s own stated rule that a
missing check is never fatal: these are newer than the gate and an older worktree
may not carry them. A suite that is PRESENT and RED is a different thing and
fails.

THE OVERRIDE IS NARROW, SCOPED AND LOUD, which is this tree's pattern and not a
new idea: `prepush_gate.py` already documents why `X64BASE_ALLOW_MASS` exists as
an env var rather than leaving `--no-verify` as the only door -- bypassing one
warning must not disable the hard-block, house-style and mandatory-tracked checks
along with it. Same reasoning, same shape:

    Windows : set X64BASE_ALLOW_TESTFAIL=1  &&  git commit ...
    POSIX   : X64BASE_ALLOW_TESTFAIL=1 git commit ...

It downgrades a red suite to a warning for ONE invocation and says so on stdout.
It is not a way to leave the suite red: a run that uses it should be the run that
fixes the tests.
"""
from __future__ import annotations

import contextlib
import io
import os
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
TESTS = HERE / "tests"
LABEL = "fullstack-tests"


# GIT VARIABLES A HOOK EXPORTS, AND WHY THE SUITE MUST NOT SEE THEM (2026-12-16).
#
# git runs pre-commit with GIT_DIR and GIT_INDEX_FILE exported so the hook's own
# git calls find the repository. In a linked worktree GIT_DIR is the worktree's
# gitdir (.git/worktrees/<name>). Every child process inherits them, so a test
# that builds a scratch repository with `git -C <tmp> init/add/commit` does not
# touch <tmp> at all: it re-initialises the REAL repository and commits into the
# branch being committed. Measured on Grimwood 2026-12-16, a commit in worktree
# labtalk-house-cs ran test_message_store_location.py from this suite, which
#   - set core.bare=true in D:\code\ccode\.git\config (every script in the
#     main checkout then stopped with "not a git work tree"), and
#   - committed "x" (author t <t@t>, a README) onto that lane's branch, so the
#     real commit failed with "cannot lock ref 'HEAD'" and had to be amended.
# The suite runs in this process, so dropping the variables here covers every
# test and every subprocess it starts. Tests are hermetic by contract: none
# reads the hook's staged index.
HOOK_GIT_ENV_VARS = (
    "GIT_DIR",
    "GIT_WORK_TREE",
    "GIT_INDEX_FILE",
    "GIT_COMMON_DIR",
    "GIT_OBJECT_DIRECTORY",
    "GIT_ALTERNATE_OBJECT_DIRECTORIES",
    "GIT_PREFIX",
    "GIT_NAMESPACE",
    "GIT_QUARANTINE_PATH",
)


def scrub_hook_git_env(env=None) -> list[str]:
    """Remove the repository-locating git variables from env (default os.environ).

    Returns the names removed, so the caller can say what it did."""
    target = os.environ if env is None else env
    removed = [k for k in HOOK_GIT_ENV_VARS if k in target]
    for k in removed:
        del target[k]
    return removed


def _venv312_python(repo: Path) -> Path | None:
    for rel in (".venv312/Scripts/python.exe", ".venv312/bin/python"):
        p = repo / rel
        if p.is_file():
            return p
    return None


def _ensure_yaml_interpreter() -> int | None:
    """The suite needs PyYAML, which the house keeps in .venv312 (CLAUDE.md, Python
    3.12 host tools). The managed git hook starts this with whatever `python3` or
    `python` is on PATH, which may not have it, and every test module that imports
    yaml would then fail to import and block the commit (Copilot review, PR 306).
    So: if yaml is missing here and the repo's .venv312 exists, re-run under it.
    Returns an exit code when it re-ran (or cannot run), None to carry on here."""
    try:
        import yaml  # noqa: F401
        return None
    except ImportError:
        pass
    repo = HERE.parent.parent
    venv = _venv312_python(repo)
    if venv is not None and Path(sys.executable).resolve() != venv.resolve():
        return subprocess.run([str(venv), str(Path(__file__).resolve())] + sys.argv[1:]).returncode
    print(f"{LABEL}: FAIL -- PyYAML is not importable by {sys.executable} and there is no "
          f"usable .venv312; build it with make_venv.ps1 (or pip install pyyaml), then commit again")
    return 2


def main() -> int:
    scrub_hook_git_env()
    if not TESTS.is_dir():
        print(f"{LABEL}: skipped -- no {TESTS.relative_to(HERE.parent.parent)} directory")
        return 0
    rc = _ensure_yaml_interpreter()
    if rc is not None:
        return rc

    # BOTH PATHS, AND THE ORDER MATTERS. This suite imports its subjects two
    # different ways and a runner that provides only one of them manufactures
    # import errors that look exactly like findings:
    #
    #   from tools.fullstack_docs import verify_dotref_router_parity_v1
    #        -> absolute package import, needs the REPO ROOT on sys.path
    #   from derive_documentation_progress import field_differences
    #        -> same-directory import, needs tools/fullstack_docs on sys.path
    #
    # Measured 2026-11-14: providing only the second made three modules report
    # "Failed to import test module" while `python -m unittest discover` from the
    # repo root ran them green. Three fabricated findings from one missing path
    # entry -- the runner's own false-negative shape, which is the thing this
    # suite's gate exists to prevent.
    REPO = HERE.parent.parent
    for entry in (str(HERE), str(REPO)):
        if entry not in sys.path:
            sys.path.insert(0, entry)

    loader = unittest.TestLoader()
    suite = loader.discover(str(TESTS), pattern="test_*.py", top_level_dir=str(TESTS))

    # Discovery failures arrive as _FailedTest entries rather than exceptions, so
    # a broken import looks like a passing run if only the count is read. Named
    # here because that is precisely the shape this suite's 7 errors had.
    if loader.errors:
        print(f"{LABEL}: FAIL -- {len(loader.errors)} module(s) could not be imported")
        for e in loader.errors:
            print(f"    {str(e).splitlines()[0][:160]}")
        return 2

    # THE SUITE'S SUBJECTS PRINT, AND A NOISY CHECK GETS DELETED.
    #
    # These tests exercise tools that report to stdout by design -- the website
    # matrix gates, the SYSREF assembler, the function catalog. Run bare, they
    # put ~40 lines into the middle of the prepush output, where every other
    # check contributes one. Measured 2026-11-14: a first version did exactly
    # that. A gate line nobody can find is a gate nobody keeps, so the subjects'
    # stdout is captured and surfaced ONLY when something failed, where it is
    # the diagnosis rather than noise.
    captured = io.StringIO()
    runner = unittest.TextTestRunner(verbosity=0, stream=captured)
    with contextlib.redirect_stdout(captured):
        result = runner.run(suite)

    total = result.testsRun
    bad = len(result.failures) + len(result.errors)
    if total == 0:
        # A tests directory that discovers nothing is a gate that was switched off
        # by a rename or a deletion, not a green suite (Copilot review, PR 306).
        print(f"{LABEL}: FAIL -- 0 tests discovered under {TESTS}; "
              "a hard gate that runs nothing is not a pass")
        return 2
    if bad == 0:
        print(f"{LABEL}: PASS -- {total} test(s), 0 failures")
        return 0

    print(f"{LABEL}: FAIL -- {bad} of {total} test(s) failed or errored")
    for case, _ in result.failures + result.errors:
        print(f"    {case}")
    # The captured output is the diagnosis now, so it goes to stderr where the
    # gate's other failures write. Tail only: a full suite's chatter buries the
    # assertion that matters.
    tail = captured.getvalue().strip().splitlines()[-40:]
    if tail:
        print("  --- last 40 lines of suite output ---", file=sys.stderr)
        for line in tail:
            print(f"  {line}", file=sys.stderr)
    if os.environ.get("X64BASE_ALLOW_TESTFAIL") == "1":
        print(f"{LABEL}: X64BASE_ALLOW_TESTFAIL=1 -- acknowledgement accepted from "
              "the environment. Downgraded to a warning for THIS invocation only. "
              "Every other check still runs. Fix the tests in this run.")
        return 0
    print(f"{LABEL}: a suite that is present and red is a finding. Fix it, or "
          "acknowledge once with X64BASE_ALLOW_TESTFAIL=1 and fix it in this run.")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
