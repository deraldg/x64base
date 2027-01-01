#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check of DotScript functions (M2 core frames, M3 and M4 proof scripts), under --script and DOTSCRIPT
# project: project.x64base.runtime
# lane: AIF-218
# owner: member.derald
# status: candidate
# entry: python src/tests/test_dotscript_functions_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_functions_test
"""Grades the M2 hand script, the M3 and M4 proof scripts and the refusals of the functions spec.

Each case runs twice, once under --script and once through DOTSCRIPT, in a
temporary folder. A case holds only when every expected text is printed and
no forbidden text is. The M3 case is F_T16 of the functions spec: the script of
REGRESSION RUN DOTSCRIPT_FUNC, run both ways with its table in the temporary
folder. The verdict of the spec itself stays with its validator.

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

PROOF = HAND.parents[1] / "dotscript_functions_regression.dts"
PROOF_MARKERS = 44
PROOF_MESSAGES = [
    "DSF_PAIR takes 2 argument(s) but got 1.",
    "DSF_PAIR takes 2 argument(s) but got 3.",
    "CALC: DSF_PAIR takes 2 argument(s) but got 0.",
    "Call to DSF_EDGE exceeds the maximum call depth of 1000.",
    "signature=DSF_EDGE($N)  active=0",
    "UPPER is a built-in function and cannot be redefined.",
    "RECNO is a built-in function and cannot be redefined.",
    "FORMULA error: division by zero",
    "VAR error: division by zero",
    "IF error: division by zero",
    "A function cannot be defined inside a SCAN, LOOP, WHILE or UNTIL body.",
    "No function named DSF_INLOOP is defined.",
    "SUM is a reserved SQL aggregate name",
    "COUNT is a reserved SQL aggregate name",
]

NEST = HAND.parents[1] / "dotscript_nesting_regression.dts"
NEST_MARKERS = 24
NEST_MESSAGES = ["self-call/recursive script call is not allowed",
                 "Call to DSN_EDGE exceeds the maximum call depth of 1000.",
                 "LOOP without ENDLOOP in the body."]
CALLS = HAND.parents[1] / "dotscript_array_calls_regression.dts"
DEFPROMO = HAND.parents[1] / "def_promo_regression.dts"
DEFPROMO_MARKERS = 29
DEFPROMO_MESSAGES = [
    "ADD takes 2 argument(s) but got 1.",
    "UPPER is a built-in function and cannot be redefined.",
    "DP_INC is already defined by FUNCTION.",
    "ADD is already defined by DEFFN.",
    "DP_JOIN takes 3 argument(s) but got 1.",
    "DEFCMD: 'USE' is a protected built-in; cannot redefine.",
    "SUM is a reserved SQL aggregate name",
    "COUNT is a reserved SQL aggregate name",
    "AVG is a reserved SQL aggregate name",
    "Call to DP_REC exceeds the maximum call depth of 64.",
    "Call to DP_REC2 exceeds the maximum call depth of 64.",
    "LOOP without ENDLOOP in the body.",
]
# Review #2218 (1): DEFFN and DEFCMD are registered only when DOTTALK_COMPONENT_EXTERNAL
# is on (DEVELOPMENT product). The LEAN CI build has neither, so the M6 cases run only
# when the build has the commands, and say so when they are skipped.
M6_CASES = {"defcmd refuses shortcut names", "defcmd standalone without functions", "deffn depth cap", "M6 DEFPROMO proof script",
             "legacy defcmd refuses shortcut names", "def refusals localized (de)"}
CALLS_MARKERS = 18
SCRIPT_DEPTH = 16  # kDotScriptMaxScriptDepth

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
    ("bad definitions", ["FUNCTION BAD1(A)", NEVER, "ENDFUNC", "FUNCTION BAD2()", "LOOP 2", NEVER, "ENDFUNC",
                         "FUNCTION BAD3()", "IF .T.", NEVER, "ENDFUNC", "FUNCTION LIST", AFTER],
     ["must be written $name", "LOOP without ENDLOOP in the body.", "IF without ENDIF",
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
    ("bare indexed assignment in a frame",
     ["FUNCTION PUT1($VALS)", "LOCAL $own", "VAR own = {0}", "$own[1] = 4", "$vals[1] = $own[1]", "ENDFUNC",
      "VAR own = {1}", "VAR vals = {2}", "PUT1($vals)", '? "R=" + $vals[1] + $own[1]'], ["R=41"], ["Unknown command"]),
    ("unbalanced loops in a body",
     ["FUNCTION BAL1()", "ENDSCAN", NEVER, "ENDFUNC", "FUNCTION BAL2()", "LOOP 2", "IF .T.", "ENDLOOP", "ENDIF", "ENDFUNC",
      "FUNCTION BAL3()", "IF .T.", "LOOP 2", "ENDIF", "ENDLOOP", "ENDFUNC", "FUNCTION LIST"],
     ["ENDSCAN without SCAN in the body", "IF without ENDIF inside LOOP", "ENDIF without IF in the body",
      "No user functions defined."], ["NEVER-RUN"]),
    ("nested loops", ["VAR n = 0", "LOOP 2", "LOOP 3", "VAR n = $n + 1", "ENDLOOP", "ENDLOOP", '? "R=" + $n'],
     ["R=6"], ["not in a LOOP"]),
    ("refused opener in a body", ["FUNCTION NOSCAN1()", "SCAN", NEVER, "ENDSCAN", "RETURN 3", "ENDFUNC",
                                  '? "R=" + NOSCAN1()'], ["no table open", "R=3"], ["NEVER-RUN"]),
    ("stop inside loops in a body",
     ["FUNCTION STOP3()", "LOCAL $X", "LOOP 3", "LOOP 3", "LOCAL $X", NEVER, "ENDLOOP", NEVER, "ENDLOOP", NEVER, "ENDFUNC",
      "STOP_ON_ERROR ERROR", "STOP3()", NEVER],
     ["ENDLOOP: STOPPED after 1 iteration(s)", "stopped (STOP_ON_ERROR ERROR)"], ["NEVER-RUN"]),
    ("defcmd refuses shortcut names",
     ["DEFCMD EL() = ? \"SHORTCUT-RAN\"", "DEFCMD el() = ? \"SHORTCUT-RAN\"",
      "DEFCMD SWITCH() = ? \"SHORTCUT-RAN\"", "DEFCMD USE() = ? \"SHORTCUT-RAN\"",
      "DEFCMD LIST", "UNDEFCMD EL",
      "VAR cnt = 0", "LP 2", '? "LP-NEXT-" + "RAN"',
      "DEFCMD LP($N) = VAR cnt = $N + 10", "DEFCMD LIST", "LP 5", '? "R=" + $cnt', "UNDEFCMD LP"],
     ["DEFCMD: EL is a built-in shortcut and cannot be redefined.",
      "DEFCMD: SWITCH is a built-in shortcut and cannot be redefined.",
      "DEFCMD: 'USE' is a protected built-in; cannot redefine.",
      "UNDEFCMD: no scratch command named 'EL'.",
      "Unknown command: LP", "LP-NEXT-RAN",
      "DEFCMD: defined LP", "LP($N) = VAR cnt = $N + 10", "R=15",
      "UNDEFCMD: removed LP"],
     ["DEFCMD: defined EL", "DEFCMD: defined SWITCH", "DEFCMD: defined USE",
      "EL() =", "SHORTCUT-RAN", "buffering", "is not closed"]),
    # AIF-222: the legacy DEFCMD forms (<NAME> = <text> and <NAME> <text>) refuse
    # shortcut names exactly as the opt-in form does, and define nothing.
    ("legacy defcmd refuses shortcut names",
     ["DEFCMD EL = legacy_eq", "DEFCMD el legacy_space", "DEFCMD SWITCH = legacy_eq",
      "DEFCMD LIST", "UNDEFCMD EL", "UNDEFCMD SWITCH",
      "DEFCMD LP = legacy_lp", "LP", "UNDEFCMD LP"],
     ["DEFCMD: EL is a built-in shortcut and cannot be redefined.",
      "DEFCMD: SWITCH is a built-in shortcut and cannot be redefined.",
      "DEFCMD: no scratch commands defined.",
      "UNDEFCMD: no scratch command named 'EL'.",
      "UNDEFCMD: no scratch command named 'SWITCH'.",
      "DEFCMD: defined LP", "legacy_lp", "UNDEFCMD: removed LP"],
     ["DEFCMD: defined EL", "DEFCMD: defined SWITCH", "legacy_eq", "legacy_space",
      "EL = legacy", "SWITCH = legacy"]),
    # AIF-222: every DEFCMD/DEFFN refusal goes through its message id, so under
    # SET LANGUAGE TO de each one prints its German catalog text.
    ("def refusals localized (de)",
     ["SET LANGUAGE TO de",
      "DEFCMD EL = legacy_eq", "DEFCMD el legacy_space", "DEFCMD EL() = ? 1",
      "DEFCMD USE = legacy_eq", "DEFCMD USE() = ? 1",
      "DEFCMD STUDENTHELLO = legacy_eq", "DEFCMD SHELLO() = ? 1",
      "UNDEFCMD NOSUCHX",
      "DEFFN UPPER = 1", "UNDEFFN UPPER", "UNDEFFN NOSUCHFN",
      "FUNCTION FN1()", "RETURN 1", "ENDFUNC", "UNDEFFN FN1",
      "SET LANGUAGE TO en"],
     ["DEFCMD: EL ist ein eingebautes Kuerzel und kann nicht neu definiert werden.",
      "DEFCMD: 'USE' ist ein geschuetzter eingebauter Befehl; er kann nicht neu definiert werden.",
      "DEFCMD: 'STUDENTHELLO' existiert bereits als nicht temporaerer Befehl; Ueberschreiben wird abgelehnt.",
      "DEFCMD: 'SHELLO' existiert bereits als nicht temporaerer Befehl; Ueberschreiben wird abgelehnt.",
      "UNDEFCMD: kein temporaerer Befehl namens 'NOSUCHX'.",
      "DEFFN: 'UPPER' ist eine eingebaute Funktion; sie kann nicht neu definiert werden.",
      "UNDEFFN: 'UPPER' ist eine eingebaute Funktion; sie kann nicht entfernt werden.",
      "UNDEFFN: keine benutzerdefinierte Funktion namens 'NOSUCHFN'.",
      "UNDEFFN: 'FN1' wurde mit FUNCTION definiert; UNDEFFN entfernt nur DEFFN-Definitionen."],
     ["is a built-in shortcut and cannot be redefined.", "is a protected built-in",
      "already exists as a non-scratch command", "no scratch command named",
      "is a builtin function", "no custom function named", "was defined with FUNCTION",
      "DEFCMD: defined"]),
    ("defcmd standalone without functions",
     ["VAR out = 0", "DEFCMD BUMP($N) = VAR out = $N * 3", "BUMP 14", '? "R=" + $out', "UNDEFCMD BUMP"],
     ["R=42"], ["Unknown command"]),
    ("deffn depth cap",
     ["DEFFN LOOPFN($N) = LOOPFN($N + 1)", "? LOOPFN(1)", "UNDEFFN LOOPFN", AFTER],
     ["Call to LOOPFN exceeds the maximum call depth of 1000.", "AFTER-OK"], []),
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
    ("postfix subscript journaled",
     ["VAR a = {10}",
      "FUNCTION F($x)", "VAR a[1] = $a[1] + 1", "RETURN $x", "ENDFUNC",
      "FUNCTION G()", "RETURN $a[1] + F(100) + $a[1]", "ENDFUNC",
      '? "TOP=" + ($a[1] + F(100) + $a[1])',
      "VAR a = {10}",
      '? "FN=" + G()'],
     ["TOP=121", "FN=121"], ["TOP=122", "FN=122"]),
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


def proof_case(folder, proof=PROOF, name="M3 proof script", messages=PROOF_MESSAGES, done="DSF-REGRESSION-DONE"):
    """A proof script, its sandbox slots and helper scripts moved into the temporary folder."""
    lines = []
    for line in proof.read_text(encoding="utf-8").splitlines():
        slot = re.fullmatch(r"SET PATH (\w+) (\w+)/sandbox", line)
        if slot:
            (Path(folder) / slot[2]).mkdir(exist_ok=True)
            line = f"SET PATH {slot[1]} {Path(folder).as_posix()}/{slot[2]}"
        lines.append(line.replace("scripts/dotscript_nesting/", f"{Path(folder).as_posix()}/"))
    return (name, lines, [*messages, done], [])


def depth_case(folder):
    """A chain of distinct scripts longer than the script depth cap."""
    for i in range(SCRIPT_DEPTH + 2):
        (Path(folder) / f"chain{i}.dts").write_text(f"VAR deep = $deep + 1\nDOTSCRIPT chain{i + 1}\n", encoding="utf-8")
    return ("script depth cap", ["VAR deep = 0", f"DOTSCRIPT {Path(folder).as_posix()}/chain0.dts",
                                 f'? "R=" + (($deep = {SCRIPT_DEPTH}) OR ($deep = {SCRIPT_DEPTH - 1}))'],
            [f"DOTSCRIPT: nesting limit reached (max {SCRIPT_DEPTH} active scripts).", "R=.T."], [])


def has_def_commands(engine, folder):
    """True when this build registers DEFFN and DEFCMD."""
    _, said = run(engine, folder, ["DEFFN USAGE", "DEFCMD USAGE"], False)
    return "Unknown command: DEFFN" not in said and "Unknown command: DEFCMD" not in said


def main():
    engine = str(Path(sys.argv[1]).resolve())
    failed = 0
    skipped = 0
    with tempfile.TemporaryDirectory() as folder:
        for helper in (NEST.parent / "dotscript_nesting").glob("*.dts"):
            (Path(folder) / helper.name).write_text(helper.read_text(encoding="utf-8"), encoding="utf-8")
        cases = [*CASES, proof_case(folder), depth_case(folder),
                 proof_case(folder, NEST, "M4 proof script", NEST_MESSAGES, "DSN-REGRESSION-DONE"),
                 proof_case(folder, CALLS, "array calls proof script", ["VAR error: division by zero"], "DSC-REGRESSION-DONE"),
                 proof_case(folder, DEFPROMO, "M6 DEFPROMO proof script", DEFPROMO_MESSAGES, "DP-REGRESSION-DONE")]
        m6 = has_def_commands(engine, folder)
        if not m6:
            print("skipped: DEFFN/DEFCMD not in this build -- the M6 cases ("
                  + ", ".join(sorted(M6_CASES)) + ") run only in a build that registers DEFFN and DEFCMD")
        for nested in (False, True):
            for name, lines, want, forbid in cases:
                if not m6 and name in M6_CASES:
                    skipped += 1
                    print(f"skip {'DOTSCRIPT' if nested else '--script '} {name}: skipped: DEFFN/DEFCMD not in this build")
                    continue
                code, said = run(engine, folder, lines, nested)
                problems = [f"missing '{w}'" for w in want if w not in said]
                problems += [f"printed '{f}'" for f in forbid if f in said]
                if name == "hand script" and len(re.findall(r"M2_\w+:PASS", said)) != len(MARKERS):
                    problems.append("wrong number of markers")
                if name == "M3 proof script":
                    got = re.findall(r"F_T\w+:(\.[TF]\.)", said)
                    if got != [".T."] * PROOF_MARKERS:
                        problems.append(f"{got.count('.T.')} of {PROOF_MARKERS} markers true")
                if name == "M4 proof script":
                    got = re.findall(r"N_T\w+:(\.[TF]\.)", said)
                    if got != [".T."] * NEST_MARKERS:
                        problems.append(f"{got.count('.T.')} of {NEST_MARKERS} markers true")
                if name == "array calls proof script":
                    got = re.findall(r"C_T\w+:(\.[TF]\.)", said)
                    if got != [".T."] * CALLS_MARKERS:
                        problems.append(f"{got.count('.T.')} of {CALLS_MARKERS} markers true")
                if name == "M6 DEFPROMO proof script":
                    got = re.findall(r"P_T\w+:(\.[TF]\.)", said)
                    if got != [".T."] * DEFPROMO_MARKERS:
                        problems.append(f"{got.count('.T.')} of {DEFPROMO_MARKERS} markers true")
                if name == "script depth cap" and said.count("DOTSCRIPT: running") != SCRIPT_DEPTH:
                    problems.append("wrong number of scripts ran")
                if code != 0:
                    problems.append(f"exit {code}")
                failed += bool(problems)
                print(f"{'FAIL' if problems else 'ok  '} {'DOTSCRIPT' if nested else '--script '} {name}"
                      + (": " + "; ".join(problems) if problems else ""))
                if problems and "-v" in sys.argv:
                    print(said)
    total = 2 * (len(CASES) + 5)
    if skipped:
        print(f"{total - failed - skipped} of {total - skipped} cases held; {skipped} skipped: DEFFN/DEFCMD not in this build")
    else:
        print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
