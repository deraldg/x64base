#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check of DotScript indexed assignment, under --script and DOTSCRIPT
# project: project.x64base.runtime
# lane: AIF-038
# owner: member.derald
# status: candidate
# entry: python src/tests/test_array_assign_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_array_assign_cli_test
"""Grades the proof script and the edge cases of indexed assignment (AIF-038).

Each case runs twice, once under --script and once through DOTSCRIPT, in a
temporary folder. A case holds only when every expected text is printed and
no forbidden text is. The verdict of REGRESSION RUN DOTSCRIPT_ARRAY_ASSIGN
itself stays with its validator.

    python3 src/tests/test_array_assign_cli.py <dottalkpp program>

-v prints the output of a failed case. Exit 0: every case held.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

PROOF = Path(__file__).resolve().parents[2] / "dottalkpp" / "data" / "scripts" / "dotscript_array_assign_regression.dts"
PROOF_MARKERS = 32
PROOF_MESSAGES = [
    "$dsa_s is not an array.",
    "Array index 3 is outside the valid range 1..2.",
    "Array index 0 is outside the valid range 1..2.",
    "Array index -1 is outside the valid range 1..2.",
    "Array index 1.5 is not an exact integer.",
    "Array index \"2\" is not an exact integer.",
    "Array index .T. is not an exact integer.",
    "Element 1 of $dsa_e is not an array and cannot be indexed.",
    "Cannot store this array in $dsa_e: the array would contain itself.",
    "Cannot store this array in $dsa_e: the array would contain itself.",
    "Cannot store this array in $dsa_w: the array would contain itself.",
    "VAR error: division by zero",
    "$dsa_s is not an array.",
    "Array index 3 is outside the valid range 1..2.",
    "Array index 1.5 is not an exact integer.",
    "Element 1 of $dsa_n is not an array and cannot be indexed.",
    "Cannot store this array in $dsa_n: the array would contain itself.",
]

A = "VAR arr = {1, 2, 3}"
KEPT = '? "KEPT:" + (($arr[1] = 1) AND ($arr[2] = 2) AND ($arr[3] = 3))'
AFTER = '? "AFTER" + "-OK"'
NEVER = '? "NEVER" + "-RUN"'
USAGE = "VAR <name>[<index>[, <index> ...]] = <expression>"

# name, lines, texts that must appear, texts that must not
CASES = [
    ("proof script", PROOF.read_text(encoding="utf-8").splitlines(), [*PROOF_MESSAGES, "DSA-REGRESSION-DONE"], []),
    ("spacing", [A, "VAR arr[ 1 ]=7", "VAR arr[2] = 8 && note", "VAR arr[3] = 'a]b,c'",
                 '? "R=" + $arr[1] + "/" + $arr[2] + "/" + $arr[3]'], ["R=7/8/a]b,c"], []),
    ("index inside index", [A, "VAR arr[$arr[2]] = 9", '? "R=" + $arr[2]'], ["VAR stored: arr[2]", "R=9"], []),
    ("unbound target", ["VAR nobody[1] = 5", '? "R=" + $nobody'], ["$nobody is not an array.", "R=$nobody"], []),
    ("text stays text", [A, "VAR s = '2'", "VAR arr[$s] = 9", "VAR arr[STR(2)] = 9", "VAR arr[nope] = 9", KEPT],
     ['Array index "2" is not an exact integer.', 'Array index "nope" is not an exact integer.', "KEPT:.T."],
     ["VAR stored: arr["]),
    ("numeric functions", [A, "VAR arr[VAL('1')] = 4", "VAR arr[AT('b', 'ab')] = 5", "VAR arr[INT(3.7)] = 6",
                           '? "R=" + $arr[1] + $arr[2] + $arr[3]'], ["R=456"], ["not an exact integer"]),
    ("tiny fraction", [A, "VAR arr[1.00000000000000000001] = 9", KEPT], ["is not an exact integer.", "KEPT:.T."], []),
    ("empty array", ["VAR none = {}", "VAR none[1] = 9"], ["Array index 1 is outside the valid range 1..0."], []),
    ("target before value", [A, "VAR arr[9] = 1 / 0", KEPT],
     ["Array index 9 is outside the valid range 1..3.", "KEPT:.T."], ["division by zero"]),
    ("bad shapes", [A, "VAR arr[] = 9", "VAR arr[1 = 9", "VAR arr[1,] = 9", "VAR arr[1] == 9", "VAR arr[1] =", KEPT],
     [USAGE, "KEPT:.T."], ["VAR stored: arr["]),
    ("sigil form unchanged", [A, "VAR $arr[1] = 9", KEPT],
     ["must start with a letter or underscore", "KEPT:.T."], []),
    ("plain VAR unchanged", ["VAR plain = {4, 5}[2]", '? "R=" + $plain'], ["VAR stored: plain", "R=5"], []),
    ("stop on error", [A, "STOP_ON_ERROR ERROR", "VAR arr[4] = 9", NEVER],
     ["Array index 4 is outside the valid range 1..3.", "stopped (STOP_ON_ERROR ERROR)"], ["NEVER-RUN"]),
    ("off continues", [A, "STOP_ON_ERROR OFF", "VAR arr[4] = 9", AFTER], ["AFTER-OK"], []),
    ("bare form", [A, "$arr[ 1 ]=7", "$arr[2] = 8 && note", "  $ARR[$arr[3]] = 'a]b,c'",
                   '? "R=" + $arr[1] + "/" + $arr[2] + "/" + $arr[3]'],
     ["VAR stored: arr[1]", "VAR stored: ARR[3]", "R=7/8/a]b,c"], ["Unknown command"]),
    ("bare nested", ["VAR grid = {{1, 2}, {3, 4}}", "$grid[1][2] = 5", "$grid[2, 1] = 6",
                     '? "R=" + $grid[1][2] + $grid[2][1]'], ["R=56"], ["Unknown command"]),
    ("bare macro", [A, "SET VAR idx = 2", "$arr[&idx] = 9", '? "R=" + $arr[2]'], ["VAR stored: arr[2]", "R=9"], []),
    ("bare same errors", [A, "$nobody[1] = 5", "$arr[9] = 1 / 0", "$arr['2'] = 9", "$list[1] = 9", KEPT],
     ["$nobody is not an array.", "Array index 9 is outside the valid range 1..3.",
      'Array index "2" is not an exact integer.', "reserved command word", "KEPT:.T."], ["division by zero"]),
    ("no bare plain assignment", ["VAR plain = 4", "$plain = 5", "$plain=6", "$plain = {1}[1]",
                                  '? "R=" + $plain'], ["Unknown command: $PLAIN", "R=4"], []),
    ("other dollar lines unchanged", [A, "$arr[1]", "$arr[1] == 9", "$arr[1] + 1 = 9", "$arr[] = 9", "$arr[1 = 9",
                                      "$arr[1] =", "$$arr[1] = 9", "$ arr[1] = 9", KEPT],
     ["Unknown command: $ARR[1]", "Unknown command: $$ARR[1]", "KEPT:.T."], ["VAR stored: arr[", USAGE]),
    ("output unchanged", [A, "? $arr[1] = 1", '? "$arr[1] = 9"', KEPT], ["$arr[1] = 9", "KEPT:.T."],
     ["VAR stored: arr["]),
    ("bare stop on error", [A, "STOP_ON_ERROR ERROR", "$arr[4] = 9", NEVER],
     ["Array index 4 is outside the valid range 1..3.", "stopped (STOP_ON_ERROR ERROR)"], ["NEVER-RUN"]),
    ("bare off continues", [A, "STOP_ON_ERROR OFF", "$arr[4] = 9", AFTER], ["AFTER-OK"], []),
    ("bare not in SQL mode", [A, "SET MODE SQL", "$arr[1] = 9", "SET MODE NATIVE", KEPT],
     ["SQL MODE: expected a SQL command", "KEPT:.T."], ["VAR stored: arr["]),
]


def field_case(folder):
    """A numeric field is a number as an index; a character field is text."""
    lines = []
    for slot in ("dbf", "indexes", "lmdb"):
        (Path(folder) / slot).mkdir(exist_ok=True)
        lines.append(f"SET PATH {slot.upper()} {Path(folder).as_posix()}/{slot}")
    lines += ["CLOSE ALL", "ERASE TABLE DSAFLD CONFIRM", "CREATE X64 DSAFLD (NUMF N(4), CHRF C(4))", "APPEND",
              'REPLACE NUMF WITH "2"', 'REPLACE CHRF WITH "3"', "GO TOP", A, "VAR arr[NUMF] = 8",
              "VAR arr[RECNO()] = 7", "VAR arr[CHRF] = 9", '? "R=" + $arr[1] + "/" + $arr[2] + "/" + $arr[3]',
              "CLOSE ALL", "ERASE TABLE DSAFLD CONFIRM"]
    return ("fields", lines, ["is not an exact integer.", "R=7/8/3"], ["VAR stored: arr[3]"])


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
        cases = [*CASES, field_case(folder)]
        for nested in (False, True):
            for name, lines, want, forbid in cases:
                code, said = run(engine, folder, lines, nested)
                problems = [f"missing '{w}'" for w in want if w not in said]
                problems += [f"printed '{f}'" for f in forbid if f in said]
                if name == "proof script":
                    got = re.findall(r"A_T\w+:(\.[TF]\.)", said)
                    if got != [".T."] * PROOF_MARKERS:
                        problems.append(f"{got.count('.T.')} of {PROOF_MARKERS} markers true")
                if code != 0:
                    problems.append(f"exit {code}")
                failed += bool(problems)
                print(f"{'FAIL' if problems else 'ok  '} {'DOTSCRIPT' if nested else '--script '} {name}"
                      + (": " + "; ".join(problems) if problems else ""))
                if problems and "-v" in sys.argv:
                    print(said)
    total = 2 * len(cases)
    print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
