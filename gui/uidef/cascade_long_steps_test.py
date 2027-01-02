#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: the check that a long step cannot hang the app, whatever the computer's pipes hold
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: src/CMakeLists.txt (ctest, cascade_long_steps_test)
"""The app sends a step to dottalkpp through a pipe and reads the answers from another. A pipe holds 4 KB on Windows and 64 KB on Linux, so working out the pay hung on Windows only (2027-01-02).
Here a stand-in for dottalkpp answers each line with a long one, far more than any pipe holds, and both ways the app talks to it must come to an end.

    python cascade_long_steps_test.py [dottalkpp]     the program is not used
"""
import subprocess
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "dottalkpp/data/systems"))
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.members import Members  # noqa: E402

TALKS = "import sys\nfor line in iter(sys.stdin.readline, ''):\n    print(line[5:].rstrip() if line.startswith('ECHO ') else 'x' * 300, flush=True)\n"
STOPS = "import sys\nsys.stdin.readline()\nprint('last words', flush=True)\n"
LINES, failures = ["y" * 300] * 3000, 0                      # 900 KB each way


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


def says(make, ask, program):
    """What comes back, or why nothing does."""
    who = make.__new__(make)
    who.count, who.engine = 0, subprocess.Popen([sys.executable, "-c", program], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8", bufsize=1)
    hung = threading.Event()
    watch = threading.Timer(60, lambda: (hung.set(), who.engine.kill()))
    watch.start()
    try:
        return [len(ask(who)) for _ in range(2)]
    except Exception as no:  # noqa: BLE001
        return "it hung" if hung.is_set() else str(no)
    finally:
        watch.cancel()
        who.engine.kill()
        who.engine.wait()


for name, make, ask in (("a step", AppEngine, lambda a: a.run(LINES, None)), ("a question to the member list", Members, lambda m: m.lines(*LINES))):
    got = says(make, ask, TALKS)
    check(got == [3000, 3000], f"{name} with long answers comes to an end, and so does the next one", got)
    got = says(make, ask, STOPS)
    check("stopped" in got and "last words" in got, f"{name}: when the program stops, its last words are told", got)

print(f"{failures} failed" if failures else "ALL PASS")
raise SystemExit(1 if failures else 0)
