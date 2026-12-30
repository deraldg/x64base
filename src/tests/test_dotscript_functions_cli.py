#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check of DotScript functions (M2 core frames), under --script and DOTSCRIPT
# project: project.x64base.runtime
# lane: AIF-218
# owner: member.derald
# status: candidate
# entry: python src/tests/test_dotscript_functions_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_functions_test
"""Grades the M2 hand script and the refusals of the functions spec.

Each case runs twice, once under --script and once through DOTSCRIPT, in a
temporary folder. A case holds only when every expected text is printed and
no forbidden text is. This is not the DOTSCRIPT_FUNC regression (M3).

    python3 src/tests/test_dotscript_functions_cli.py <dottalkpp program>

-v prints the output of a failed case. Exit 0: every case held.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HAND = Path(__file__).resolve().parents[2] / "dottalkpp" / "data" / "scripts" / "dotscript" / "functions_m2_hand_check.dts"
MARKERS = ["return_value", "local_shadow", "recursion", "depth_1000", "runs_once", "caller_local",
           "array_result", "new_global", "in_loop", "redefine"]

ONE = ["FUNCTION ONE1($A)", "RETURN $A", "ENDFUNC"]
AFTER = '? "AFTER" + "-OK"'
NEVER = '? "NEVER" + "-RUN"'

# name, lines, texts that must appear, texts that must not
CASES = [
    ("hand script", HAND.read_text(encoding="utf-8").splitlines(),
     ["M2-HAND-BEGIN", *[f"M2_{m}:PASS" for m in MARKERS], "User functions (8):", "M2-HAND-END"], [":FAIL"]),
    ("arity", [*ONE, "? ONE1(1, 2)", "CALC ONE1()", AFTER],
     ["ONE1 takes 1 argument(s) but got 2.", "CALC: ONE1 takes 1 argument(s) but got 0.", "AFTER-OK"], []),
    ("depth cap", ["FUNCTION DEEP1($N)", "RETURN DEEP1($N + 1)", "ENDFUNC", "? DEEP1(1)", *ONE, '? "R=" + ONE1(5)'],
     ["Call to DEEP1 exceeds the maximum call depth of 1000.", "R=5"], []),
    ("built-ins stay", ["FUNCTION UPPER($A)", "RETURN 1", "ENDFUNC", "FUNCTION RECNO()", "RETURN 1", "ENDFUNC",
                        '? UPPER("kept")'],
     ["UPPER is a built-in function", "RECNO is a built-in function", "KEPT"], []),
    ("outside a frame", ["LOCAL $X", "RETURN 1", "ENDFUNC", "FUNCTION INFO NOPE1", AFTER],
     ["LOCAL is allowed only inside a function.", "RETURN is allowed only inside a function.",
      "ENDFUNC without FUNCTION", "No function named NOPE1 is defined.", "AFTER-OK"], []),
    ("bad definitions", ["FUNCTION BAD1(A)", NEVER, "ENDFUNC", "FUNCTION BAD2()", "LOOP 2", NEVER, "ENDLOOP", "ENDFUNC",
                         "FUNCTION BAD3()", "IF .T.", NEVER, "ENDFUNC", "FUNCTION LIST", AFTER],
     ["must be written $name", "LOOP is not yet allowed inside a function body.", "IF without ENDIF",
      "No user functions defined.", "AFTER-OK"], ["NEVER-RUN"]),
    ("definition context", ["IF .T.", "FUNCTION CTX1()", NEVER, "ENDFUNC", "ENDIF",
                            "LOOP 1", "FUNCTION CTX2()", NEVER, "ENDFUNC", "ENDLOOP", "FUNCTION LIST"],
     ["cannot be defined inside an IF block", "cannot be defined inside a SCAN, LOOP, WHILE or UNTIL body",
      "No user functions defined."], ["NEVER-RUN"]),
    ("open at the end", ["FUNCTION OPEN1()", NEVER], ["no ENDFUNC before the end of the script"], ["NEVER-RUN"]),
    ("call context", [*ONE, "REPLACE X WITH ONE1(1)", "COUNT FOR ONE1(1)", "SET FILTER TO ONE1(1)",
                      "SQLSEL SELECT ONE1(1) FROM T"],
     ["cannot be called in REPLACE", "cannot be called in a FOR clause", "cannot be called in SET FILTER",
      "cannot be called in SQLSEL"], []),
    ("locals", ["FUNCTION LOC1($A)", "LOCAL $A", "RETURN $A", "ENDFUNC", '? "R=" + LOC1(8)'],
     ["Variable $A is already declared in this function.", "R=8"], []),
    ("IF levels", ["FUNCTION EARLY1()", "IF .T.", "IF .T.", "RETURN 2", "ENDIF", "ENDIF", NEVER, "ENDFUNC",
                   "IF EARLY1() = 2", AFTER, "ELSE", NEVER, "ENDIF"], ["AFTER-OK"], ["NEVER-RUN"]),
    ("failed RETURN", ["FUNCTION ZERO1()", "RETURN 1 / 0", "ENDFUNC", "CALC ZERO1()"], ["CALC: division by zero"], []),
    ("stop unwinds", ["FUNCTION STOP1()", "LOCAL $X, $Y", "LOCAL $X", NEVER, "ENDFUNC",
                      "FUNCTION STOP2()", "STOP1()", NEVER, "ENDFUNC", "STOP_ON_ERROR ERROR", "STOP2()", NEVER],
     ["already declared in this function", "stopped (STOP_ON_ERROR ERROR)"], ["NEVER-RUN"]),
    ("macro expands once", ["SET VAR m = 100", "VAR cnt = 0",
                            "FUNCTION BUMP($x)", "VAR cnt = $cnt + 1", "SET VAR m = 200", "RETURN $x", "ENDFUNC",
                            "FUNCTION OUTER()", "RETURN BUMP(1) + &m", "ENDFUNC",
                            '? "OUT=" + OUTER()', '? "CNT=" + $cnt'],
     ["OUT=101", "CNT=1"], ["OUT=201", "CNT=2"]),
    ("macro recursion explicit stack", ["SET VAR callm = REC($n - 1)",
                                        "FUNCTION REC($n)", "IF $n < 1", "RETURN 0", "ENDIF",
                                        "VAR r = &callm", "RETURN $r", "ENDFUNC",
                                        '? "R200=" + REC(200)', '? REC(1001)'],
     ["R200=0", "Call to REC exceeds the maximum call depth of 1000."], []),
    ("sql aggregates reserved", ["FUNCTION SUM($x)", "RETURN $x", "ENDFUNC",
                                 "FUNCTION COUNT($x)", "RETURN $x", "ENDFUNC",
                                 "FUNCTION AVG($x)", "RETURN $x", "ENDFUNC",
                                 "FUNCTION LIST", AFTER],
     ["SUM is a reserved SQL aggregate name", "COUNT is a reserved SQL aggregate name",
      "AVG is a reserved SQL aggregate name", "No user functions defined.", "AFTER-OK"], []),
    # Review #2150: a RETURN from inside an IF closes those IF levels in leave_frame(),
    # so the E15 list of open IFs must be trimmed too. No false report, and no stop.
    ("return inside IF, E15", ["FUNCTION SIGN2($n)", "IF $n < 0", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "? SIGN2(-5)", AFTER],
     ["-1", "AFTER-OK"], ["is not closed"]),
    ("return inside nested IFs, E15", ["FUNCTION NEST2($n)", "IF $n < 0", "IF $n < -1", "RETURN -2", "ENDIF", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "? NEST2(-5)", "? NEST2(-1)", AFTER],
     ["-2", "-1", "AFTER-OK"], ["is not closed"]),
    ("return inside IF, STOP_ON_ERROR ERROR", ["STOP_ON_ERROR ERROR", "FUNCTION SIGN2($n)", "IF $n < 0", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "? SIGN2(-5)", AFTER],
     ["-1", "AFTER-OK"], ["is not closed", "stopped (STOP_ON_ERROR"]),
    ("return inside nested IFs, STOP_ON_ERROR ERROR", ["STOP_ON_ERROR ERROR", "FUNCTION NEST2($n)", "IF $n < 0", "IF $n < -1", "RETURN -2", "ENDIF", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "? NEST2(-5)", AFTER],
     ["-2", "AFTER-OK"], ["is not closed", "stopped (STOP_ON_ERROR"]),
    ("return inside IF, caller IF stays open, E15", ["FUNCTION SIGN2($n)", "IF $n < 0", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "IF .T.", "? SIGN2(-5)", "ENDIF", AFTER],
     ["-1", "AFTER-OK"], ["is not closed"]),
    ("return inside IF, script IF left open still reported", ["FUNCTION SIGN2($n)", "IF $n < 0", "RETURN -1", "ENDIF", "RETURN 1", "ENDFUNC", "? SIGN2(-5)", "IF .T.", '? "OPEN" + "-IF"'],
     ["-1", "OPEN-IF", "IF block is not closed; ENDIF is missing"], []),
]


def run(engine, folder, lines, nested):
    path = Path(folder) / "case.dts"
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    if nested:
        outer = Path(folder) / "outer.dts"
        outer.write_text(f"DOTSCRIPT {path.as_posix()}\n", encoding="utf-8")
        path = outer
    done = subprocess.run([engine, "--script", str(path)], cwd=folder, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                          errors="replace", timeout=60)
    return done.returncode, done.stdout


def main():
    engine = str(Path(sys.argv[1]).resolve())
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        for nested in (False, True):
            for name, lines, want, forbid in CASES:
                code, said = run(engine, folder, lines, nested)
                problems = [f"missing '{w}'" for w in want if w not in said]
                problems += [f"printed '{f}'" for f in forbid if f in said]
                if name == "hand script" and len(re.findall(r"M2_\w+:PASS", said)) != len(MARKERS):
                    problems.append("wrong number of markers")
                if code != 0:
                    problems.append(f"exit {code}")
                failed += bool(problems)
                print(f"{'FAIL' if problems else 'ok  '} {'DOTSCRIPT' if nested else '--script '} {name}"
                      + (": " + "; ".join(problems) if problems else ""))
                if problems and "-v" in sys.argv:
                    print(said)
    total = 2 * len(CASES)
    print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
