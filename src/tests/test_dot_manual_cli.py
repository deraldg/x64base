#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check that every example in the three Dot documents of the user manual prints what the page says
# project: project.x64base.dotscript
# lane: AIF-224
# owner: member.derald
# status: experimental
# entry: python src/tests/test_dot_manual_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_dot_manual_cli_test (builds with DOTTALK_COMPONENT_DOT)
"""The examples of the Dot manual chapters run as printed (AIF-224).

    python3 src/tests/test_dot_manual_cli.py <dottalkpp program>

In docs/manuals/user/dot.md, dot-language-guide.md and dot-quick-reference.md:

- a ```dot block is a program, and the ```text block after it is what it prints;
  a first line `DOT 1.0 && name.prg` saves it under that name, and a block without a
  first line gets one;
- a ```dotscript block holds lines for the dot prompt, or the script that its first
  line `&& name.dts` names;
- every row of a table headed `Example | Prints` is run as `? example`.

The guide also has to name every rule (DL1 and up) of the language reference in its
"Rules:" lines. The quick reference has to name every word of the grammar, every error
id and every built-in function.

Learn Dot runs as a reader would, one example after the other. In the guide every
chapter starts with fresh tables, and in the quick reference every block does.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

MANUAL = Path(__file__).resolve().parents[2] / "docs/manuals/user"
REFERENCE = "docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md"
BLOCK = re.compile(r"^```(dot|dotscript)\n(.*?)^```\n(?:\s*```text\n(.*?)^```\n)?", re.M | re.S)
NAMED = re.compile(r"(?:DOT 1\.0 )?&& (\w+\.(?:prg|dts))\n")
TABLE = re.compile(r"^\| Example \| Prints \|\n\|[-| ]+\|\n((?:\|.*\n)+)", re.M)
ROW = re.compile(r"^\| `(.+?)` \| `(.+?)` \|", re.M)


def main():
    engine = str(Path(sys.argv[1]).resolve())
    total = failed = 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        data = Path(tmp).resolve() / "data"
        scripts = data / "scripts"
        fresh = Path(tmp) / "fresh"

        def prompt(*lines):
            """What these lines print at the prompt, between two marks."""
            env = {k: v for k, v in os.environ.items() if k != "DOTTALK_ERRORSTOP"}
            env["DOTTALK_DATA"] = data.as_posix()
            said = subprocess.run([engine], cwd=data, input="\n".join(['? "MARK" + "1"', *lines, '? "MARK" + "2"', "QUIT"]) + "\n",
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  encoding="utf-8", errors="replace", timeout=120, env=env).stdout
            part = re.sub(r"\x1b\[[0-9;]*m|\r", "", said).split("MARK1\n", 1)[-1].split("MARK2", 1)[0]
            return re.sub(r"(?m)^(?:\. )+", "", part).strip("\n")

        def check(where, want, got):
            nonlocal total, failed
            total += 1
            if want.rstrip("\n") != got:
                failed += 1
                print(f"--- FAILED: {where}", "expected:", want.rstrip("\n"), "printed:", got, sep="\n")

        def save(name, text):
            (scripts / name).write_text(text, encoding="utf-8", newline="\n")

        for page in ("dot.md", "dot-language-guide.md", "dot-quick-reference.md"):
            text = (MANUAL / page).read_text(encoding="utf-8")
            own = page != "dot.md"
            guide = page == "dot-language-guide.md"
            chapter = 0
            if data.exists():
                shutil.rmtree(data)
            if own:   # the tables of the chapter
                shutil.copytree(fresh, data)
            else:
                scripts.mkdir(parents=True)
            for block in BLOCK.finditer(text):
                kind, body, want = block.groups()
                where = f"{page}:{text.count(chr(10), 0, block.start()) + 1}"
                named = NAMED.match(body)
                now = text.count("\n## ", 0, block.start())
                if own and (now != chapter or not guide):
                    chapter = now
                    shutil.rmtree(data)
                    shutil.copytree(fresh, data)
                if kind == "dotscript" and not named:
                    said = prompt(*body.splitlines())
                    if want is not None:
                        check(where, want, said)
                    if not own and not fresh.exists():   # the first lines at the prompt make the tables
                        shutil.copytree(data, fresh)
                    continue
                name = named[1] if named else "example.prg"
                save(name, body if kind == "dotscript" or body.startswith("DOT ") else "DOT 1.0\n" + body)
                if want is not None:
                    check(where, want, prompt("DO " + name))
                elif named and own and not guide:   # a file that the next block uses
                    shutil.copy(scripts / name, fresh / "scripts" / name)
                elif not named:
                    check(where, "a text block with what it prints", "")
            if guide:
                named_rules = set()
                for line in re.findall(r"^Rules: .*$", text, re.M):
                    for first, last in re.findall(r"DL(\d+)(?: to DL(\d+))?", line):
                        named_rules.update(range(int(first), int(last or first) + 1))
                rules = {int(n) for n in re.findall(r"^- \*\*DL(\d+) ", (MANUAL.parents[2] / REFERENCE).read_text(encoding="utf-8"), re.M)}
                check(page + ": rules of the reference that it leaves out or that do not exist", "[]",
                      str(sorted(rules ^ named_rules)) if rules else "no rules found")
            rows = [r for table in TABLE.finditer(text) for r in ROW.findall(table[1])]
            if rows:
                save("rows.prg", "DOT 1.0\n" + "".join(f"? {example}\n" for example, _ in rows))
                got = prompt("DO rows").split("\n")
                for i, (example, want) in enumerate(rows):
                    check(f"{page}: {example}", want, got[i] if i < len(got) else "(nothing)")
                check(page + ": rows of the tables", str(len(rows)), str(len(got)))
        for what, source, found in (
                ("words of the grammar", REFERENCE, r'(?<=[ (])"([A-Z]{2,})"(?=[^`]*?^```\n\nReserved words)'),
                ("error ids", "src/help/helpdata_messages.cpp", r'"((?:DOT|TREE)_[A-Z_]+)", "RUNTIME:\w+", "ERROR"'),
                ("built-in functions", "src/cli/expr/function_signature.cpp", r'^ +\{"([A-Z0-9_]+)", +\{')):
            names = set(re.findall("(?m)" + found, (MANUAL.parents[2] / source).read_text(encoding="utf-8")))
            missing = sorted(n for n in names if not re.search(rf"\b{n}\b", text))
            check(f"{page}: every one of the {what}", "0 missing", f"{len(missing)} missing" if names else "none found in " + source)
            if missing:
                print(*missing)
    print(f"{total - failed} of {total} examples of the Dot chapters print what the page says")
    return 1 if failed or total < 2 else 0


if __name__ == "__main__":
    sys.exit(main())
