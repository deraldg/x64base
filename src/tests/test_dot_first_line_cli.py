#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check that the first line decides how a .prg runs
# project: project.x64base.dotscript
# lane: AIF-224
# owner: member.derald
# status: candidate
# entry: python src/tests/test_dot_first_line_cli.py <dottalkpp program> [--dot]
# invoked_by: ctest dottalkpp_dot_first_line_cli_test
"""A .prg whose first line is DOT <version> is never run as DotScript (AIF-224).

    python3 src/tests/test_dot_first_line_cli.py <dottalkpp program> [--dot]

A build without Dot refuses the file and runs nothing in it. Use --dot for a build
with Dot, which runs it as Dot.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*m")
REFUSED = " is a Dot program, and this build does not include Dot."
RAN = '? "BODY" + "-RAN"'
TRANSLATED = {
    "es": "es un programa Dot y esta compilaci\u00f3n no incluye Dot.",
    "fr": "est un programme Dot et cette version compil\u00e9e n'inclut pas Dot.",
    "de": "ist ein Dot-Programm, und dieser Build enth\u00e4lt Dot nicht.",
    "it": "\u00e8 un programma Dot e questa build non include Dot.",
    "pt-BR": "\u00e9 um programa Dot, e esta compila\u00e7\u00e3o n\u00e3o inclui o Dot.",
    "nl": "is een Dot-programma en deze build bevat Dot niet.",
}
# First lines that mark a Dot program, and first lines that do not.
MARKED = {"plain": "DOT 1.0", "other": "DOT 9.0", "lower": "dot 1.0", "spaces": "DOT \t 1.0  ",
          "comment": "DOT 1.0 && payroll", "tight": "DOT 1.0&& payroll", "bom": "\ufeffDOT 1.0",
          "crlf": "DOT 1.0\r"}
UNMARKED = {"blank": "\nDOT 1.0", "after": "&& payroll\nDOT 1.0", "indent": " DOT 1.0",
            "alone": "DOT", "three": "DOT 1.0 more", "joined": "DOT1.0", "none": "&& plain"}


def main():
    engine = str(Path(sys.argv[1]).resolve())
    with_dot = "--dot" in sys.argv[2:]
    total = failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp).resolve() / "data"
        scripts = data / "scripts"
        scripts.mkdir(parents=True)

        def put(name, *lines):
            (scripts / name).write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
            return (scripts / name).as_posix()

        def run(lines=(), args=()):
            env = {k: v for k, v in os.environ.items() if k != "DOTTALK_ERRORSTOP"}
            env["DOTTALK_DATA"] = data.as_posix()
            done = subprocess.run([engine, *args], cwd=data, input="\n".join([*lines, "QUIT"]) + "\n",
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  encoding="utf-8", errors="replace", timeout=60, env=env)
            return ANSI.sub("", done.stdout).replace("\\", "/"), done.returncode

        def check(name, got, want=(), ban=(), refusals=None, code=None):
            nonlocal total, failed
            said, returned = got
            total += 1
            wrong = ["missing: " + w for w in want if w not in said]
            wrong += ["must not appear: " + b for b in ban if b in said]
            if refusals is not None and said.count(REFUSED) != refusals:
                wrong.append(f"{said.count(REFUSED)} refusals, not {refusals}")
            if code is not None and returned != code:
                wrong.append(f"exit code {returned}, not {code}")
            if wrong:
                failed += 1
                print("--- FAILED CASE: " + name, *wrong, said, sep="\n")

        for name, first in MARKED.items():
            put("m_" + name + ".prg", first, RAN)
        if with_dot:
            for name in MARKED:
                right = ["DOT: m_other.prg:1: error DOT_VERSION: This engine runs DOT 1.0, not DOT 9.0."]
                check("runs as Dot: " + name, run(["DO m_" + name]), right if name == "other" else ["BODY-RAN"],
                      ["Unknown command", "DOTSCRIPT: running"] + ["BODY-RAN"] * (name == "other"), 0)
        else:
            check("every marked first line is refused", run(["DO m_" + n for n in MARKED]),
                  ["scripts/m_" + n + ".prg" + REFUSED for n in MARKED],
                  ["BODY-RAN", "Unknown command", "DOTSCRIPT: running"], len(MARKED))

        for name, first in UNMARKED.items():
            put("u_" + name + ".prg", first, '? "BODY" + "-' + name + '"')
        check("every other .prg runs as DotScript", run(["DO u_" + n for n in UNMARKED]),
              ["BODY-" + n for n in UNMARKED], refusals=0)
        (scripts / "empty.prg").write_bytes(b"")
        check("an empty .prg runs", run(["DO empty"]), ["DOTSCRIPT: running"], refusals=0)
        put("old.dts", "DOT 1.0", RAN)
        check("a .dts is never a Dot program", run(["DO old", "DOTSCRIPT old"]),
              ["BODY-RAN", "Unknown command: DOT"], refusals=0)

        pay = put("pay.prg", "DOT 1.0", RAN)
        put("pay.dts", '? "OTHER" + "-RAN"')
        want, ban, times = (["BODY-RAN"], [], 0) if with_dot else ([pay + REFUSED], ["BODY-RAN"], 1)
        check("a .dts of the same name does not run instead", run(["DO pay", "RUN pay", "DO pay.prg"]),
              want, [*ban, "OTHER-RAN"], 3 * times)
        check("DO WHICH still shows the file", run(["DO WHICH pay"]), ["Runs: " + pay], refusals=0)
        check("TEST does the same", run(["TEST " + pay]), want, ban, times)
        check("--script does the same", run(args=["--script", pay]), want, [*ban, "Unknown command"], times, 0 if with_dot else 2)
        check("--script still runs an unmarked .prg",
              run(args=["--script", (scripts / "u_none.prg").as_posix()]), ["BODY-none"], refusals=0)

        if with_dot:
            report(total, failed)
            return 1 if failed else 0

        out = scripts / "pay.log"
        out.write_text("keep", encoding="utf-8")
        run(["DO pay OUT " + out.as_posix()])
        check("OUT does not touch an existing transcript", (out.read_text(encoding="utf-8"), 0), ["keep"])

        for mode, want, ban in (("ERROR", ["(STOP_ON_ERROR ERROR)"], ["AFTER-RAN"]), ("OFF", ["AFTER-RAN"], [])):
            put("caller.dts", "STOP_ON_ERROR " + mode, "DO pay", '? "AFTER" + "-RAN"')
            check("the caller sees an error, STOP_ON_ERROR " + mode, run(["DO caller"]),
                  want, ["BODY-RAN", *ban], 1)

        for lang, text in TRANSLATED.items():
            check("translated: " + lang, run(["SET LANGUAGE TO " + lang, "DO pay"]), [text], ["BODY-RAN"], 0)

    report(total, failed)
    return 1 if failed else 0


def report(total, failed):
    print(f"{total - failed} of {total} cases passed")


if __name__ == "__main__":
    sys.exit(main())
