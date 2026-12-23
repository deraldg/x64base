#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: nested workspaces across sessions: a parent is not retired while another session's child is live
# project: project.x64base.runtime
# lane: AIF-078
# owner: member.derald
# status: candidate
"""
Nested workspaces across dottalkpp processes (AIF-078).

    python tools/checks/workspace_two_sessions.py --exe <dottalkpp> [--verbose]

WORKSPACE DESTROY used to ask only its own session for children, so it retired a
parent whose child another session had declared. A script file runs in one
process and cannot ask this. Every arm reads the saved catalog, not a message.

The catalog lives in a new folder under dottalkpp/data/tmp, removed at the end.
Exit 0 = all arms pass, 1 = an arm failed, 2 = no verdict.
"""
from __future__ import annotations

import argparse
import shutil
import sys
import tempfile
from pathlib import Path

from fkey_two_sessions import DATA, Session

NAME = "WORKSPACE_TWO_SESSIONS"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", required=True, help="the dottalkpp to test")
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()
    exe = str(Path(a.exe).resolve())

    (DATA / "tmp").mkdir(exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="ws2s_", dir=DATA / "tmp"))
    slot = f"SET PATH WORKSPACES tmp/{root.name}"
    sessions: list[Session] = []
    log: list[str] = []
    arms: list[tuple[str, bool]] = []

    def session(label: str) -> Session:
        s = Session(exe)
        s.label = label
        sessions.append(s)
        run(s, slot)
        return s

    def run(s: Session, *commands: str) -> list[str]:
        out = s.run(*commands)
        log.extend([f"-- {s.label}: {'; '.join(commands)}", *out])
        return out

    def live(name: str) -> bool:
        """Does the saved catalog hold a live row of this name? Read by a fresh process."""
        s = session("look")
        text = "\n".join(run(
            s, f"SET PATH DBF tmp/{root.name}", "USE WORKSPACES NOINDEX", "GO TOP",
            f'LOCATE FOR ALLTRIM(WS_NAME) = "{name}" .AND. ALLTRIM(SUPERSEDED) = "0"',
            f'? "ROWLIVE:" + (ALLTRIM(WS_NAME) = "{name}" .AND. ALLTRIM(SUPERSEDED) = "0")'))
        s.close()
        if "ROWLIVE:.T." not in text and "ROWLIVE:.F." not in text:
            raise RuntimeError(f"the catalog row of {name} did not print")
        return "ROWLIVE:.T." in text

    def arm(name: str, ok: bool) -> None:
        arms.append((name, ok))

    try:
        one, two = session("one"), session("two")
        run(one, "WORKSPACE NEW WTP", "WORKSPACE NEW WTK UNDER WTP")
        run(two, "WORKSPACE NEW WTP")
        if not (live("WTP") and live("WTK")):
            raise RuntimeError("the parent and child were not saved")

        run(two, "WORKSPACE DESTROY WTP")
        arm("T1 DESTROY keeps a parent whose child another session declared", live("WTP"))

        three = session("three")
        run(three, "WORKSPACE DELETE WTP")
        arm("T2 DELETE keeps it too", live("WTP"))

        # A save writes a new row with no parent on it; the birth row still has it.
        run(one, "WORKSPACE SAVE WTK MEMO")
        run(two, "WORKSPACE DESTROY WTP")
        arm("T3 the same after the child was saved", live("WTP") and live("WTK"))

        run(one, "WORKSPACE DESTROY WTK")
        if live("WTK"):
            raise RuntimeError("the child could not be retired")
        run(two, "WORKSPACE DESTROY WTP")
        arm("T4 with the child gone, DESTROY retires the parent", not live("WTP"))

        run(one, "WORKSPACE NEW WTL UNDER WTP")
        arm("T5 NEW does not nest under a parent another session retired", not live("WTL"))

        run(one, "WORKSPACE NEW WTM")
        arm("T6 an ordinary NEW still works", live("WTM"))
    except RuntimeError as e:
        print("\n".join(log))
        print(f"{NAME}: NO VERDICT -- {e}")
        return 2
    finally:
        for s in sessions:
            if s.p.poll() is None:
                s.close()
        shutil.rmtree(root, ignore_errors=True)

    good = all(ok for _, ok in arms)
    if a.verbose or not good:
        print("\n".join(log))
    for name, ok in arms:
        print(f"  {'PASS' if ok else 'FAIL'}  {name}")
    print(f"{NAME}: {'PASS' if good else 'FAIL'} -- {sum(ok for _, ok in arms)} of {len(arms)} arms")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
