#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check of DO and DOTSCRIPT file lookup (.prg and .dts)
# project: project.x64base.runtime
# lane: AIF-220
# owner: member.derald
# status: candidate
# entry: python src/tests/test_do_prg_lookup_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_do_prg_lookup_cli_test
"""DO and RUN prefer .prg and fall back to .dts; DOTSCRIPT runs .dts only (AIF-220).

    python3 src/tests/test_do_prg_lookup_cli.py <dottalkpp program>
"""
import difflib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*m")
NOTICE = "DO: no "


def main():
    engine = str(Path(sys.argv[1]).resolve())
    total = failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        data = root / "data"
        default = data / "scripts"
        slot = data / "slot"
        caller = data / "caller"
        for d in (default, slot, caller):
            d.mkdir(parents=True)

        def put(path, tag, extra=()):
            path.parent.mkdir(parents=True, exist_ok=True)
            lines = ['VAR dpwho = "' + tag + '"', '? "RAN-' + tag + '"', *extra]
            path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            return path.as_posix()

        prg = put(default / "onlyprog.prg", "ONLYPROG")
        dts = put(default / "onlyscript.dts", "ONLYSCRIPT")
        both_prg = put(default / "both.prg", "BOTH-PRG")
        both_dts = put(default / "both.dts", "BOTH-DTS")
        put(default / "upper.PRG", "UPPER-PRG")
        earlier = put(slot / "order.dts", "SLOT-DTS")
        later = put(default / "order.prg", "DEFAULT-PRG")
        slot_prg = put(slot / "slotscript.prg", "SLOT-PRG")
        put(default / "slotscript.prg", "DEFAULT-SLOT-PRG")
        sibling = put(caller / "sibling.dts", "CALLER-DTS")
        put(slot / "sibling.prg", "SLOT-SIBLING-PRG")
        nested = put(caller / "nested.prg", "NESTED-PRG")
        put(caller / "caller.prg", "CALLER",
            ["DO sibling", "DO nested", "DO WHICH sibling", "DOTSCRIPT WHICH sibling"])
        qualified_prg = put(data / "folder" / "qual.prg", "QUAL-PRG")
        put(data / "folder" / "qual.dts", "QUAL-DTS")
        decoy = put(data / "tests" / "nowhere.prg", "TESTS-DECOY")
        put(data / "nowhere.prg", "CWD-DECOY")

        def run(lines):
            env = {k: v for k, v in os.environ.items()
                   if k not in ("DOTTALK_ERRORSTOP", "DOTTALK_DATA")}
            env["DOTTALK_DATA"] = data.as_posix()
            text = "\n".join(["SET TALK OFF", "SET PATH SCRIPTS " + slot.as_posix(),
                              *lines, "QUIT"]) + "\n"
            done = subprocess.run([engine], cwd=data, input=text, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                  errors="replace", timeout=60, env=env)
            said = ANSI.sub("", done.stdout).replace("\r\n", "\n")
            # Windows prints native separators. Compare paths with forward slashes.
            normalized = said.replace("\\", "/") if os.name == "nt" else said
            return normalized, said, done.returncode

        def report(name, lines, want, said, raw, code=None):
            print("--- FAILED CASE: " + name)
            print("--- commands: " + " | ".join(lines))
            if code is not None:
                print(f"--- exit code: {code}")
            # The checks look for substrings, so compare each missing one with
            # the closest line that the command actually printed.
            actual_lines = raw.splitlines()
            for expected in want:
                if expected in said:
                    continue

                def score(line):
                    matcher = difflib.SequenceMatcher(None, expected, line)
                    return matcher.find_longest_match(0, len(expected), 0, len(line)).size

                closest = max(actual_lines, key=score) if actual_lines else ""
                print("--- expected (escaped): " + ascii(expected))
                print("--- closest actual (escaped): " + ascii(closest))
                for d in difflib.unified_diff([expected], [closest], fromfile="expected",
                                              tofile="actual", lineterm=""):
                    print(d)
            print("--- full output:")
            print(raw)
            print("--- end failed case: " + name)
            sys.stdout.flush()

        def check(name, lines, want=(), forbid=(), notices=None):
            nonlocal total, failed
            total += 1
            said, raw, code = run(lines)
            problems = [f"missing '{w}'" for w in want if w not in said]
            problems += [f"printed '{f}'" for f in forbid if f in said]
            count = said.count(NOTICE)
            if notices is not None and count != notices:
                problems.append(f"{count} fallback notice(s), expected {notices}")
            failed += bool(problems)
            print(f"{'FAIL' if problems else 'ok  '} {name}" +
                  (": " + "; ".join(problems) if problems else ""))
            if problems:
                report(name, lines, want, said, raw, code)

        check("DO bare name runs .prg", ["DO onlyprog"],
              [f"DOTSCRIPT: running {prg}", "RAN-ONLYPROG"], notices=0)
        check("DO bare name falls back to .dts with a notice", ["do onlyscript"],
              [f"DO: no onlyscript.prg; running {dts} (use DOTSCRIPT for .dts scripts)",
               "RAN-ONLYSCRIPT"], notices=1)
        check("DO prefers .prg and names the shadowed .dts", ["DO both"],
              ["RAN-BOTH-PRG", f"shadowed: {both_dts}"], ["RAN-BOTH-DTS"], notices=0)
        check("DOTSCRIPT bare name runs .dts only", ["DOTSCRIPT both", "DOTSCRIPT onlyprog"],
              ["RAN-BOTH-DTS", "DOTSCRIPT: script not found."],
              ["RAN-BOTH-PRG", "RAN-ONLYPROG"], notices=0)
        check("DO explicit extensions are exact", ["DO both.dts", "DO both.prg", "DO onlyprog.prg"],
              ["RAN-BOTH-DTS", "RAN-BOTH-PRG", "RAN-ONLYPROG"], notices=0)
        check("DO explicit missing .prg does not fall back", ["DO onlyscript.prg"],
              ["DOTSCRIPT: script not found."], ["RAN-ONLYSCRIPT"], notices=0)
        check("DOTSCRIPT explicit .dts", ["DOTSCRIPT both.dts"],
              ["RAN-BOTH-DTS"], ["RAN-BOTH-PRG"], notices=0)
        check("DOTSCRIPT refuses explicit .prg",
              ["DOTSCRIPT both.prg", f'DOTSCRIPT "{both_prg}"', "DOTSCRIPT @both.prg",
               "DOTSCRIPT upper.PRG", "DOTSCRIPT TRACE both.prg", "DOTSCRIPT WHICH both.prg"],
              ["DOTSCRIPT: 'both.prg' is a .prg program; DOTSCRIPT runs .dts scripts. Use DO both.prg.",
               "Use DO upper.PRG."],
              ["RAN-BOTH-PRG", "RAN-BOTH-DTS", "RAN-UPPER-PRG"])
        check("RUN behaves like DO: bare name prefers .prg", ["RUN both", "RUN both.prg", "RUN onlyscript"],
              ["RAN-BOTH-PRG", "shadowed: " + both_dts, "RAN-ONLYSCRIPT",
               "RUN: no onlyscript.prg"],
              ["RAN-BOTH-DTS"])
        check("RUN WHICH shows the DO rungs", ["RUN WHICH both"],
              ["RUN WHICH both  [bare name, at the prompt]",
               f"exists   {both_prg}", f"exists   {both_dts}", f"Runs: {both_prg}"],
              ["RAN-BOTH"], notices=0)
        check("the first place with either file wins", ["DO order", "DO slotscript"],
              [f"DOTSCRIPT: running {earlier}", f"shadowed: {later}",
               f"DOTSCRIPT: running {slot_prg}"],
              ["RAN-DEFAULT-PRG", "RAN-DEFAULT-SLOT-PRG"], notices=1)
        check("a .prg caller searches its own folder first", ["DO " + (caller / "caller").as_posix()],
              [f"DOTSCRIPT: running {sibling}", f"DOTSCRIPT: running {nested}",
               "DO WHICH sibling  [bare name, inside a script]",
               "DOTSCRIPT WHICH sibling  [bare name, inside a script]"],
              ["RAN-SLOT-SIBLING-PRG"], notices=1)
        check("absolute and qualified paths", 
              ["DO " + (data / "folder" / "qual").as_posix(),
               "DO " + (default / "onlyscript").as_posix(),
               "DO folder/qual"],
              [f"DOTSCRIPT: running {qualified_prg}", "RAN-ONLYSCRIPT"],
              ["RAN-QUAL-DTS"], notices=1)
        check("never the working directory or tests", ["DO nowhere"],
              ["DOTSCRIPT: script not found.", "Tried (default scripts)"],
              ["RAN-TESTS-DECOY", "RAN-CWD-DECOY", decoy])
        check("DO WHICH shows .prg and .dts rungs and runs nothing",
              ["DO WHICH both", "DO WHICH onlyscript", "DO WHICH missing"],
              ["DO WHICH both  [bare name, at the prompt]",
               f"exists   {both_prg}", f"exists   {both_dts}", f"Runs: {both_prg}",
               f"missing  {(default / 'onlyscript.prg').as_posix()}", f"Runs: {dts}",
               "Not found: DO missing would report script not found."],
              ["RAN-BOTH", "RAN-ONLYSCRIPT"], notices=0)
        check("DOTSCRIPT WHICH shows .dts rungs only",
              ["DOTSCRIPT WHICH both", "DOTSCRIPT WHICH onlyprog"],
              ["DOTSCRIPT WHICH both  [bare name, at the prompt]", f"Runs: {both_dts}",
               "Not found: DOTSCRIPT onlyprog would report script not found."],
              [f"exists   {both_prg}", "RAN-BOTH"], notices=0)
        for bare in ("DO", "RUN", "DOTSCRIPT"):
            usage = "  " + bare + " WHICH <file>"
            for label, command in (("", bare), (" with trailing spaces", bare + "   ")):
                check("bare " + bare + label + " prints usage", [command],
                      ["Usage:", usage], ["script not found."], notices=0)

        transcript = (data / "out.txt")
        check("DO shares TRACE and OUT", ["DO TRACE onlyprog", "DO both.prg OUT " + transcript.as_posix()],
              ["DO TRACE: resolver search order:", "1) calling script's folder",
               "3) DATA/scripts: <name>.prg, then <name>.dts", "4) user scripts",
               f"DOTSCRIPT TRACE: resolved: {prg}", "RAN-ONLYPROG", "RAN-BOTH-PRG"],
              ["tests/<typed>"])
        total += 1
        out = transcript.read_text(encoding="utf-8", errors="replace") if transcript.exists() else ""
        ok = "RAN-BOTH-PRG" in out
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} DO OUT writes the transcript")
        if not ok:
            if not transcript.exists():
                print("--- transcript file does not exist: " + str(transcript))
            report("DO OUT writes the transcript", ["DO both.prg OUT " + transcript.as_posix()],
                   ["RAN-BOTH-PRG"], out, out)
        check("DOTSCRIPT TRACE describes its own search", ["DOTSCRIPT TRACE onlyscript"],
              ["DOTSCRIPT TRACE: resolver search order:", "2) SET PATH SCRIPTS: <name>.dts",
               "never the working directory, never tests/", "RAN-ONLYSCRIPT"],
              ["tests/<typed>", "<name>.prg, then"])
        check("each command has its own usage", ["DO USAGE", "DOTSCRIPT USAGE"],
              ["  DO WHICH <file>", "  DOTSCRIPT WHICH <file>", "This is not a FoxPro interpreter."])
        check("translated fallback notice", ["SET LANGUAGE TO es", "DO onlyscript"],
              ["DO: no existe onlyscript.prg", "RAN-ONLYSCRIPT"])

        # DO WHILE, DO CASE and DO...ENDDO were not loop syntax at the prompt or
        # in a script before AIF-220: the line looked for a file and the next
        # line still ran. Those forms keep their previous lookup.
        control = ["DO WHILE .F.", '? "AFTER-WHILE"', "DO CASE", '? "AFTER-CASE"',
                   "ENDDO", '? "AFTER-ENDDO"', "LOOP 2", '? "LOOP-BODY"', "ENDLOOP",
                   "VAR DO = 1"]
        check("DO WHILE, DO CASE and ENDDO at the prompt", control,
              [f"Tried (SCRIPTS): {(slot / 'WHILE .F.').as_posix()}", "CASE.dts",
               "AFTER-WHILE", "AFTER-CASE", "Unknown command: ENDDO", "AFTER-ENDDO",
               "Invalid variable name 'DO': reserved control word"],
              ["RAN-", "CASE.prg"])
        caller_control = caller / "control.dts"
        caller_control.write_text("\n".join(control) + "\n", encoding="utf-8")
        check("DO WHILE, DO CASE and ENDDO inside a script",
              ["DOTSCRIPT " + caller_control.as_posix()],
              ["WHILE .F.", "CASE.dts", "AFTER-WHILE", "AFTER-CASE", "Unknown command: ENDDO",
               "AFTER-ENDDO", "Invalid variable name 'DO': reserved control word"],
              ["RAN-", "is not closed"])
        nest = caller / "nest_outer.prg"
        nest.write_text("\n".join([
            "DOTSCRIPT " + (caller / "nest_inner.dts").as_posix(),
            "DOTSCRIPT both",
            '? "AFTER-NEST"',
        ]) + "\n", encoding="utf-8")
        (caller / "nest_inner.dts").write_text("\n".join([
            "DO both",
            "DOTSCRIPT both",
            "RUN both",
            "DOTSCRIPT both",
        ]) + "\n", encoding="utf-8")
        fn = caller / "fn_verb.dts"
        fn.write_text("\n".join([
            "FUNCTION DPL_VERB()",
            "DO both",
            "DOTSCRIPT both",
            "RUN both",
            "RETURN 1",
            "ENDFUNC",
            "? DPL_VERB()",
            "DOTSCRIPT both",
        ]) + "\n", encoding="utf-8")
        check("a function body keeps DO, RUN and DOTSCRIPT distinct",
              ["DO " + fn.as_posix()],
              ["RAN-BOTH-PRG", "RAN-BOTH-DTS"], notices=0)

        check("nested scripts restore the typed verb",
              ["DO " + nest.as_posix(), "DOTSCRIPT both", "RUN both"],
              ["RAN-BOTH-PRG", "RAN-BOTH-DTS", "AFTER-NEST"],
              notices=0)

        check("WHILE loop still runs a DO in its body",
              ["VAR dpn = 0", "LOOP 3", "DO onlyprog", "ENDLOOP"],
              ["RAN-ONLYPROG"])

    print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
