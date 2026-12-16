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
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
TESTS = HERE / "tests"
LABEL = "fullstack-tests"


def main() -> int:
    if not TESTS.is_dir():
        print(f"{LABEL}: skipped -- no {TESTS.relative_to(HERE.parent.parent)} directory")
        return 0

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
