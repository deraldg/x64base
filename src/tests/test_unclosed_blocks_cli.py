#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check of unclosed-block reports, under --script and DOTSCRIPT
# project: project.x64base.runtime
# lane: AIF-219
# owner: member.derald
# status: candidate
# entry: python src/tests/test_unclosed_blocks_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_unclosed_blocks_cli_test
"""A block left open at the end of a script is reported (AIF-219, E15).

Each shared case runs under --script and through DOTSCRIPT in a temporary
folder. The reports are compared exactly: file name, line, severity and block.
The exit code is not graded, because 1.0 gives exit codes no new meaning.

    python3 src/tests/test_unclosed_blocks_cli.py <dottalkpp program>

-v prints the output of a failed case. Exit 0: every case held.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPORT = re.compile(r"SCRIPT: [^\n]*?([\w-]+\.dts):(\d+): (warning|error): (\w+) block is not closed; "
                    r"(\w+) is missing before the end of the script\.")
BODY = '? "BODY" + "-RAN"'
AFTER = '? "AFTER" + "-RAN"'
OPENERS = {"IF": "IF 1 = 2", "SCAN": "SCAN", "LOOP": "LOOP 2", "WHILE": "WHILE ID < 3", "UNTIL": "UNTIL ID > 2"}


def table(folder):
    lines = []
    for slot in ("dbf", "indexes", "lmdb"):
        (Path(folder) / slot).mkdir(exist_ok=True)
        lines.append(f"SET PATH {slot.upper()} {Path(folder).as_posix()}/{slot}")
    return lines + ["CLOSE ALL", "ERASE TABLE UBTAB CONFIRM", "CREATE X64 UBTAB (ID N(4))", "APPEND",
                    'REPLACE ID WITH "1"', "APPEND", 'REPLACE ID WITH "2"', "GO TOP"]


def write(folder, name, lines):
    path = Path(folder) / name
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path.as_posix()


def run(engine, folder, lines, env=None, piped=False):
    text = "\n".join(lines) + "\n"
    environ = {k: v for k, v in os.environ.items() if k != "DOTTALK_ERRORSTOP"}
    environ.update(env or {})
    args = [engine] if piped else [engine, "--script", write(folder, "case.dts", lines)]
    done = subprocess.run(args, cwd=folder, input=text if piped else "", stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
                          timeout=60, env=environ)
    return done.stdout


def main():
    engine = str(Path(sys.argv[1]).resolve())
    total = failed = 0

    def check(name, said, reports, want=(), forbid=()):
        nonlocal total, failed
        total += 1
        got = [(f, int(n), sev, o) for f, n, sev, o, c in REPORT.findall(said) if c == "END" + o]
        problems = [] if got == list(reports) else [f"reports {got}, expected {list(reports)}"]
        if said.count("block is not closed") != len(got):
            problems.append("malformed report")
        problems += [f"missing '{w}'" for w in want if w not in said]
        problems += [f"printed '{f}'" for f in forbid if f in said]
        failed += bool(problems)
        print(f"{'FAIL' if problems else 'ok  '} {name}" + (": " + "; ".join(problems) if problems else ""))
        if problems and "-v" in sys.argv:
            print(said)

    with tempfile.TemporaryDirectory() as folder:
        setup = table(folder)

        def both(name, lines, reports=(), want=(), forbid=(), stop=None, env=None, pre=(), sub=(), early=False):
            """reports: (line, severity, opener) in the script under test; sub: full reports of sub.dts."""
            for nested in (False, True):
                file = "inner.dts" if nested else "case.dts"
                offset = 0 if nested else len(pre)
                expect = [*sub, *((file, n + offset, sev, o) for n, sev, o in reports)]
                if nested:
                    outer = [*pre, f"DOTSCRIPT {write(folder, file, lines)}"]
                    stopped = f"{file}:{reports[0][0] if reports else 0}: stopped (STOP_ON_ERROR {stop})"
                else:
                    outer = [*pre, *lines]
                    stopped = f"SCRIPT: stopped (STOP_ON_ERROR {stop}) at: end of script"
                said = run(engine, folder, outer, env)
                check(f"{'DOTSCRIPT' if nested else '--script '} {name}", said, expect,
                      [*want, *([stopped] if stop else [])], [*forbid, *([] if stop or early else ["stopped (STOP_ON_ERROR"])])

        for kind, opener in OPENERS.items():
            pre = setup if kind in ("SCAN", "WHILE", "UNTIL") else ()
            both(f"{kind} warns", ["* comment", "", opener, BODY], [(3, "warning", kind)], forbid=["BODY-RAN"], pre=pre)
            for level in ("ERROR", "WARNING"):
                both(f"{kind} stops under {level}", [f"STOP_ON_ERROR {level}", opener, BODY],
                     [(2, "error", kind)], forbid=["BODY-RAN"], stop=level, pre=pre)
            both(f"{kind} closed is silent", ["STOP_ON_ERROR ERROR", "IF 1 = 1" if kind == "IF" else opener, BODY,
                                               "END" + kind, AFTER], want=["BODY-RAN", "AFTER-RAN"], pre=pre)

        both("true branch still runs", ["IF 1 = 1", BODY], [(1, "warning", "IF")], want=["BODY-RAN"])
        both("ELSE branch still runs", ["IF 1 = 2", AFTER, "ELSE", BODY], [(1, "warning", "IF")],
             want=["BODY-RAN"], forbid=["AFTER-RAN"])
        both("nested, outermost first", ["IF 1 = 1", "IF 1 = 1", "ENDIF", "if 1 = 1", "LOOP 1"],
             [(1, "warning", "IF"), (4, "warning", "IF"), (5, "warning", "LOOP")])
        # Review #2020 item 2: a loop body with an unmatched opener leaves the outer loop open;
        # E15 reports the outer opener (warning by default, error + stop under STOP_ON_ERROR).
        both("unmatched nested LOOP warns", ["LOOP 2", "LOOP 2", BODY, "ENDLOOP", AFTER],
             [(1, "warning", "LOOP")], forbid=["BODY-RAN", "AFTER-RAN"])
        both("unmatched nested LOOP stops under ERROR",
             ["STOP_ON_ERROR ERROR", "LOOP 2", "LOOP 2", BODY, "ENDLOOP", AFTER],
             [(2, "error", "LOOP")], forbid=["BODY-RAN", "AFTER-RAN"], stop="ERROR")
        both("continued lines are counted", ["VAR a = ;", "1", "IF 1 = ;", "1"], [(3, "warning", "IF")])
        both("removed LP shortcut opens nothing", ["LP 2", AFTER], want=["Unknown command: LP", "AFTER-RAN"],
             forbid=["buffering", "is not closed"])
        both("USAGE opens nothing", ["STOP_ON_ERROR ERROR", "IF USAGE", "SCAN USAGE", "LOOP USAGE", "WHILE USAGE",
                                     "UNTIL USAGE", AFTER], want=["AFTER-RAN"])
        both("refused SCAN opens nothing", ["CLOSE ALL", "SCAN", AFTER], want=["AFTER-RAN"])
        both("SET ERRORSTOP", ["SET ERRORSTOP TO ERROR", "LOOP 1"], [(2, "error", "LOOP")], stop="ERROR")
        both("environment default", ["LOOP 1"], [(1, "error", "LOOP")], stop="ERROR", env={"DOTTALK_ERRORSTOP": "ERROR"})
        both("turned off again", ["STOP_ON_ERROR ERROR", "STOP_ON_ERROR OFF", "LOOP 1"], [(3, "warning", "LOOP")])
        both("an earlier stop is not followed by a report", ["STOP_ON_ERROR ERROR", "IF 1 = 1", "NOSUCHCOMMAND"],
             want=["stopped (STOP_ON_ERROR ERROR"], forbid=["at: end of script"], early=True)

        # A called script: reported once, by the called script, and the caller goes on as before.
        inner = write(folder, "sub.dts", ["* comment", "IF 1 = 2", BODY])
        both("called script reported once", [f"DOTSCRIPT {inner}", AFTER, "ENDIF", "ERROR_STATUS"],
             want=["Message  : OK"], forbid=["AFTER-RAN", "BODY-RAN"], sub=[("sub.dts", 2, "warning", "IF")])
        both("stop in a called script stops the caller", ["STOP_ON_ERROR ERROR", f"DOTSCRIPT {inner}", "ENDIF", AFTER],
             want=["sub.dts:2: stopped (STOP_ON_ERROR ERROR)"], forbid=["AFTER-RAN"],
             sub=[("sub.dts", 2, "error", "IF")], early=True)
        outer_if = write(folder, "plain.dts", [BODY])
        both("caller's own IF survives a call", ["IF 1 = 1", f"DOTSCRIPT {outer_if}"], [(1, "warning", "IF")],
             want=["BODY-RAN"])

        check("--script  QUIT inside IF is deliberate", run(engine, folder, ["IF 1 = 1", "QUIT"]), [])
        check("--script  cancelled WHILE is let go", run(engine, folder, ["WHILE 1 = 1", "CANCEL", AFTER]), [],
              want=["AFTER-RAN"])
        check("stdin     no report without --script", run(engine, folder, ["IF 1 = 1", BODY], piped=True), [],
              want=["BODY-RAN"])

        # A stop at the end of the script undoes the transaction the script opened.
        for nested in (False, True):
            run(engine, folder, [*setup, "CLOSE ALL"])
            lines = [*setup[:3], "STOP_ON_ERROR ERROR", "USE UBTAB", "SET MODE SQL", "BEGIN",
                     "UPDATE UBTAB SET ID = 7 WHERE ID = 1", "IF 1 = 1"]
            file = "inner.dts" if nested else "case.dts"
            said = run(engine, folder, [f"DOTSCRIPT {write(folder, file, lines)}"] if nested else lines)
            back = run(engine, folder, [*setup[:3], "USE UBTAB", "GO TOP", '? "ID=" + ID'])
            check(f"{'DOTSCRIPT' if nested else '--script '} stop undoes the open transaction", said + back,
                  [(file, 9, "error", "IF")],
                  want=["UPDATE staged 1 row", "stopped (STOP_ON_ERROR ERROR)", "the script stopped", "ID=1"], forbid=["ID=7"])
        run(engine, folder, [*setup[:3], "ERASE TABLE UBTAB CONFIRM"])

    print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
