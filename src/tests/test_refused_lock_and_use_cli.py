#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of a refused LOCK and a failed USE: recorded as errors a script can stop on or ask about
# project: project.x64base.dotscript
# lane: AIF-219
# owner: member.derald
# status: candidate
# entry: python src/tests/test_refused_lock_and_use_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_refused_lock_and_use_test
"""A script can tell that LOCK or USE was refused.

Until 2026-12-30 both only printed a message, so STOP_ON_ERROR ERROR let the script go on without its lock or its
table. Another program holds the lock in these cases.

    python3 src/tests/test_refused_lock_and_use_cli.py <dottalkpp program>

-v prints what the programs said in a failed case. Exit 0: every case held. Everything is written to a temporary folder.
"""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_two_program_writes_cli import Program  # noqa: E402

ON, STOPPED = "WENT ON", "stopped (STOP_ON_ERROR"
STATE = '? "STATE=" + ERROR_STATE()'

# name, the script, what it must print, what it must not print. T is locked by the other program, U is free.
CASES = [
    ("LOCK TABLE refused stops the script", ["STOP_ON_ERROR ERROR", "USE T", "LOCK TABLE"], ["LOCK: failed", STOPPED], [ON]),
    ("LOCK refused stops the script", ["STOP_ON_ERROR ERROR", "USE T", "LOCK"], ["LOCK: failed", STOPPED], [ON]),
    ("LOCK <n> refused stops the script", ["STOP_ON_ERROR ERROR", "USE T", "LOCK 1"], ["LOCK: failed", STOPPED], [ON]),
    ("LOCK without a table stops the script", ["STOP_ON_ERROR ERROR", "CLOSE", "LOCK"], [STOPPED], [ON]),
    ("LOCK refused, OFF: goes on, and can be asked", ["USE T", "ERROR_CLEAR", "LOCK TABLE", STATE], ["STATE=ERROR", ON], [STOPPED]),
    ("LOCK granted records nothing", ["STOP_ON_ERROR WARNING", "USE U", "LOCK TABLE", "UNLOCK TABLE", "LOCK", "UNLOCK"],
     ["LOCK: table locked.", "UNLOCK: table unlocked.", ON], [STOPPED]),
    ("USE of a missing table stops the script", ["STOP_ON_ERROR ERROR", "USE NOTHERE"], ["NOTHERE", STOPPED], [ON]),
    ("USE of a broken file stops the script", ["STOP_ON_ERROR ERROR", "USE BROKEN"], [STOPPED], [ON]),
    ("USE with an unknown word stops the script", ["STOP_ON_ERROR ERROR", "USE U SIDEWAYS"], ["refused", STOPPED], [ON]),
    ("USE missing, OFF: goes on, and can be asked", ["ERROR_CLEAR", "USE NOTHERE", STATE], ["STATE=ERROR", ON], [STOPPED]),
    ("USE of a table open here is fine", ["STOP_ON_ERROR WARNING", "USE U", "USE U"], ["already open", ON], [STOPPED]),
    ("USE of a table open elsewhere is a warning", ["STOP_ON_ERROR ERROR", "USE U", "SELECT 2", "ERROR_CLEAR", "USE U", STATE],
     ["already open", "STATE=WARNING", ON], [STOPPED]),
    ("a warning stops under WARNING", ["STOP_ON_ERROR WARNING", "USE U", "SELECT 2", "USE U"], ["already open", STOPPED], [ON]),
    ("UNLOCK TABLE of another's lock says so", ["USE T", "UNLOCK TABLE"], ["UNLOCK: nothing released. The table is locked by"],
     ["UNLOCK: table unlocked"]),
    ("UNLOCK <n> of another's record lock says so", ["USE R", "UNLOCK 1"], ["UNLOCK: nothing released. Record 1 is locked by"],
     ["record 1 unlocked"]),
    ("USE that would drop waiting changes is refused and stops the script",
     ["STOP_ON_ERROR ERROR", "USE U", "TABLE ON", "REPLACE N WITH 5", "USE U2"], ["USE canceled.", STOPPED], [ON]),
    ("a transaction is not saved after a failed USE",
     ["USE U", "SET MODE SQL", "SQLSEL BEGIN TRANSACTION", "SQLSEL INSERT INTO U (N) VALUES (7)", "USE NOTHERE", "SQLSEL COMMIT", "SET MODE NATIVE"],
     ["COMMIT refused"], []),
]


def main():
    args = [a for a in sys.argv[1:] if a != "-v"]
    engine = str(Path(args[0]).resolve())
    failed = 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        dbf = Path(home) / "dbf"
        for sub in ("dbf", "indexes", "lmdb"):
            (Path(home) / sub).mkdir()
        other = Program(engine, home, table=None)
        for t in ("T", "U", "R", "U2"):
            other.say(f"CREATE X64 {t} (N N(6))", "APPEND", "REPLACE N WITH 1", "CLOSE")
        (dbf / "BROKEN.dbf").write_bytes(b"\x64")
        other.say("SELECT 1", "USE T", "LOCK TABLE", "SELECT 2", "USE R", "LOCK 1")
        for name, lines, want, forbid in CASES:
            script = Path(home) / "case.dts"
            script.write_text("\n".join([*lines, f'? "{ON}"', ""]), encoding="ascii")
            me = Program(engine, home, table=None)
            said = me.say(f"DOTSCRIPT {script.as_posix()}")
            me.quit()
            ok = all(w in said for w in want) and not any(f in said for f in forbid)
            failed += not ok
            print(("ok   " if ok else "LOST ") + name)
            if not ok and "-v" in sys.argv:
                print(said)
        holds = other.say("SELECT 1", "LOCK STATUS")
        ok = "locked" in holds and "unlocked" not in holds.split("\n")[0]
        failed += not ok
        print(("ok   " if ok else "LOST ") + "the other program still holds its lock")
        if not ok and "-v" in sys.argv:
            print(holds)
        other.quit()
    total = len(CASES) + 1
    print(f"{total - failed} of {total} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
