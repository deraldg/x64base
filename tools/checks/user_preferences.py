#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: saved member preferences: USER PREF, their effect at login and logout, and the script rule
# project: project.x64base.runtime
# lane: AIF-045
# owner: member.derald
# status: candidate
"""
Saved member preferences through the real program (USER PREF, SYSPREF).

    python tools/checks/user_preferences.py --exe <dottalkpp> [--verbose]

Each arm starts new processes on a member list of its own, made with BBS INIT in a
scratch data folder beside the clone (scratch_data.py) and removed at the end. A
REGRESSION spec cannot do this: it would have to log in and change the preferences
of whoever runs it.

A preference takes effect at login only at a real console. The console arms use a
pseudo-terminal, which Windows Python does not have; there they print SKIPPED.

Exit 0 = every arm that ran passed, 1 = an arm failed, 2 = no verdict.
"""
from __future__ import annotations

import argparse
import os
import re
import select
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
NAME = "USER_PREFERENCES"
PW = "scratch-owner-1"
LOGIN = f"USER LOGIN member.derald {PW}"
ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")


def scratch(*args: str) -> str:
    r = subprocess.run([sys.executable, str(HERE / "scratch_data.py"), *args],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"scratch_data.py {args[0]}: {r.stdout}{r.stderr}")
    return r.stdout.strip().splitlines()[-1]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", required=True, help="the dottalkpp to test")
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()

    log: list[str] = []
    arms: list[tuple[str, bool]] = []
    skipped = 0
    folder = None

    def script(*commands: str) -> str:
        """A new process with the commands on a pipe: not a console."""
        text = "\n".join([f"SET PATH DATA {data.as_posix()}", *commands, "QUIT", ""])
        r = subprocess.run([str(exe)], cwd=data, input=text, capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=60)
        out = ANSI.sub("", r.stdout + r.stderr)
        log.extend([f"-- pipe: {'; '.join(commands)}", out])
        return out

    def console(*commands: str) -> str:
        """The same at a pseudo-terminal."""
        import pty
        import termios
        master, slave = pty.openpty()
        attrs = termios.tcgetattr(slave)
        attrs[3] &= ~termios.ECHO            # so a command never reads as its own answer
        termios.tcsetattr(slave, termios.TCSANOW, attrs)
        p = subprocess.Popen([str(exe)], cwd=data, stdin=slave, stdout=slave, stderr=slave)
        os.close(slave)
        text = "\n".join([f"SET PATH DATA {data.as_posix()}", *commands, "QUIT", ""])
        os.write(master, text.encode())
        got, end = b"", time.time() + 60
        while time.time() < end:
            if select.select([master], [], [], 0.2)[0]:
                try:
                    chunk = os.read(master, 65536)
                except OSError:
                    break
                if not chunk:
                    break
                got += chunk
            elif p.poll() is not None:
                break
        if p.poll() is None:
            p.kill()
            p.wait()
            raise RuntimeError("the console session did not end")
        os.close(master)
        out = ANSI.sub("", got.decode("utf-8", "replace")).replace("\r", "")
        log.extend([f"-- console: {'; '.join(commands)}", out])
        return out

    def arm(name: str, ok: bool) -> None:
        arms.append((name, ok))

    try:
        folder = scratch("make", "--name", "userpref")
        data = Path(folder)
        exe = Path(a.exe).resolve()

        out = script("USER STORE")
        if str(data / "metadata") not in out.replace("/", os.sep) or "origin   : STARTER LIST" not in out:
            raise RuntimeError("the program did not start empty in the scratch data folder")
        out = script("BBS INIT", "USER LOGIN member.derald", f"USER PASSWD member.derald {PW}")
        if "password set" not in out:
            raise RuntimeError("the scratch member list could not be set up")

        out = script("USER PREF SET LANGUAGE it")
        arm("P1 nobody logged in: refused", "refused: log in first" in out)
        out = script(LOGIN, "USER PREF SET LANGUAGE klingon", "USER PREF SET COLOR plaid",
                     "USER PREF SET SHOESIZE 9", "USER PREF")
        arm("P2 an unknown value or name is refused and nothing is saved",
            out.count("nothing saved") == 2 and "no preference named SHOESIZE" in out
            and out.count("(not set)") == 2)
        out = script(LOGIN, "USER PREF SET LANGUAGE it", "USER PREF SET COLOR amber", "USER PREF")
        arm("P3 a saved preference is used at once",
            "LANGUAGE : it   now it" in out and "COLOR : AMBER   now AMBER" in out)
        out = script(LOGIN, "USER PREF")
        arm("P4 a login on a pipe leaves the session as it was",
            "LANGUAGE : it   now en-US" in out and "COLOR : AMBER   now AMBER" not in out
            and "using your saved" not in out)
        out = script(LOGIN, "USER PREF APPLY", "USER PREF")
        arm("P5 USER PREF APPLY uses them there",
            "using your saved LANGUAGE it, COLOR AMBER" in out and "LANGUAGE : it   now it" in out)

        if sys.platform == "win32":
            skipped = 4
        else:
            out = console(LOGIN, "USER PREF")
            arm("P6 a console login applies them",
                "using your saved LANGUAGE it, COLOR AMBER" in out and "LANGUAGE : it   now it" in out)
            before = re.search(r"COLOR is .*", console("COLOR"))
            out = console(LOGIN, "USER LOGOUT", "SET LANGUAGE STATUS", "COLOR")
            arm("P7 USER LOGOUT puts the language and the color back",
                "Message locale: en-US" in out and before is not None and before.group(0) in out)
            out = console(LOGIN, "SET LANGUAGE TO fr", "USER PREF", "USER LOGOUT", "SET LANGUAGE STATUS")
            arm("P8 SET LANGUAGE typed after the login wins, and stays",
                "LANGUAGE : it   now fr" in out and re.search(r": fr\b", out.split("LOGOUT")[-1]) is not None)
            (data / "pref_login.dts").write_text(f"{LOGIN}\nUSER PREF\n", encoding="ascii")
            out = console(f"DOTSCRIPT {(data / 'pref_login.dts').as_posix()}")
            arm("P9 a login inside a DOTSCRIPT at a console does not apply them",
                "LANGUAGE : it   now en-US" in out and "using your saved" not in out)

        script(LOGIN, "USER PREF CLEAR LANGUAGE")
        out = script(LOGIN, "USER PREF APPLY", "USER PREF")
        arm("P10 a cleared preference is gone and the other one stays",
            "using your saved COLOR AMBER" in out and "LANGUAGE : (not set)   now en-US" in out)
    except (RuntimeError, subprocess.TimeoutExpired) as e:
        print("\n".join(log))
        print(f"{NAME}: NO VERDICT -- {e}")
        return 2
    finally:
        if folder:
            scratch("remove", folder)

    good = all(ok for _, ok in arms)
    if a.verbose or not good:
        print("\n".join(log))
    for name, ok in arms:
        print(f"  {'PASS' if ok else 'FAIL'}  {name}")
    if skipped:
        print("  SKIPPED  P6..P9: no pseudo-terminal on Windows; log in at a console to see them")
    print(f"{NAME}: {'PASS' if good else 'FAIL'} -- {sum(ok for _, ok in arms)} of {len(arms)} arms"
          + (f", {skipped} skipped" if skipped else ""))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
