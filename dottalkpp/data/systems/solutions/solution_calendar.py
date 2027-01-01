# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: putting rows of a solution on a Google calendar, by the engine's own GOOGLE command
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution_work.py (the button of a form) and solution.py --google (is everything ready, before the app opens)
"""The word calendar. The engine does the work: GOOGLE PUT CAL (docs/manuals/user/google.md) makes a calendar match the rows of a table, on a
calendar it made itself, and sees no other. Here the rows of an output become that table, in a folder that is thrown away.

Nothing goes to Google unless the app was started with -Google. The engine lets only a member with the permission host.shell use the network, so
-Google asks for a member's name and password. They are in the memory of the app while it is open, and in no file.
"""
from __future__ import annotations

import datetime as dt
import os
import re
import subprocess
import tempfile
from pathlib import Path

from company_kit.steps import Refused

DATA = Path(__file__).resolve().parents[2]              # where the engine runs
FIELDS = (("EVKEY", 60), ("TITLE", 200), ("STARTS", 16), ("ENDS", 16), ("PLACE", 100), ("NOTE", 250))
CLOCK = re.compile(r"([01]?\d|2[0-3]):([0-5]\d)")
GUIDE = "docs/manuals/user/google.md"
PRESS = 300                                             # seconds a button may take


def plain(text):
    """A value for the table. | is between the columns there, and a line is a row."""
    return " ".join("".join(c if c.isprintable() else " " for c in str(text)).replace("|", "/").split())


def event(key, title, day, clock, minutes, place, note):
    """One row of the table. day: 20270102. clock: 15:30, or None for the whole day."""
    title = plain(title)
    if day is None:
        raise Refused(f"{title or key} has no day")
    starts, ends = f"{day[:4]}-{day[4:6]}-{day[6:]}", ""
    if clock:
        if not (m := CLOCK.fullmatch(clock.strip())):
            raise Refused(f"{title}: {clock} is not a time such as 15:30")
        begin = dt.datetime.fromisoformat(f"{starts} {int(m[1]):02}:{m[2]}")
        starts, ends = f"{begin:%Y-%m-%d %H:%M}", f"{begin + dt.timedelta(minutes=minutes):%Y-%m-%d %H:%M}"
    row = [plain(key), title, starts, ends, plain(place or ""), plain(note or "")]
    for (name, holds), v in zip(FIELDS, row):
        if len(v.encode()) > holds:
            raise Refused(f"{title[:40]}: {name.lower()} can be {holds} letters long, and this is {len(v.encode())}")
    if not row[0] or not title:
        raise Refused(f"An event needs a key and a title, and {title or row[0] or 'one'} has not both")
    return row


def shown(row):
    return f"{row[2]}{row[3][10:] and ' to' + row[3][10:]} {row[1]}" + "".join(f" ({v})" for v in row[4:] if v)


def engine(program, login, lines, timeout):
    """What the engine says to these lines, by a pipe, so that the password is in no file."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("SOLUTION_")} | {"DOTTALK_ALLOW_HOST_COMMANDS": "1", "DOTTALK_ALLOW_NETWORK": "1"}
    try:
        done = subprocess.run([str(program)], cwd=DATA, env=env, input="\n".join([f"USER LOGIN {login[0]} {login[1]}".rstrip(), *lines, "QUIT"]) + "\n",
                              capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout)
        return done.stdout + "\n" + done.stderr
    except subprocess.TimeoutExpired as e:
        return (e.stdout.decode("utf-8", "replace") if isinstance(e.stdout, bytes) else e.stdout or "") + "\nGOOGLE: no answer in time"


def told(said, login):
    """The engine's own words about the login and about Google, without the password."""
    lines = [line.strip(" .") for line in said.splitlines() if re.match(r"[ .]*(GOOGLE\b|USER LOGIN:)", line)]
    return [line.replace(login[1], "...") if login[1] else line for line in lines]


def member():
    """Who logged in when the app was started with -Google, or None."""
    name = os.environ.get("SOLUTION_MEMBER", "")
    return (name, os.environ.get("SOLUTION_PASSWORD", "")) if name else None


def wrong_login(login):
    return not re.fullmatch(r"[\w.-]+", login[0]) or bool(re.search(r"[\r\n]|&&", login[1]))


class Calendar:
    """What one form puts on a calendar. It goes when the form has nothing left to refuse, and never in a case or a try."""

    def __init__(self, solution):
        self.table, self.name, self.rows = solution.upper(), "", None

    def add(self, name, rows):
        if len({r[0] for r in rows}) != len(rows):
            raise Refused("Two rows have the same key, so they cannot both be on the calendar")
        self.name, self.rows = plain(name), rows

    def lines(self):
        return [f"Google calendar {self.name}, {len(self.rows)} event{'' if len(self.rows) == 1 else 's'}:", *(shown(r) for r in self.rows)] if self.rows is not None else []

    def keep(self, folder):
        """In a case: what would go, in a file for the case to look at."""
        if self.rows is not None:
            folder.mkdir(parents=True, exist_ok=True)
            (folder / "calendar.txt").write_text("\n".join(self.lines()) + "\n", encoding="utf-8")
        return self.lines()

    def finish(self, program, room):
        """room: a folder of the app, under the engine's own. IMPORTSQL takes no file name with a space in it, and the rest of the path may have one."""
        if self.rows is None:
            return []
        if not (login := member()):
            raise Refused("This app was not started with -Google, so it sends nothing. Close it, and start it with -Google at the end of the command")
        if wrong_login(login):
            raise Refused("That is no member name, or the password has && in it, which the engine cannot read here")
        with tempfile.TemporaryDirectory(prefix="google-", dir=room) as tmp:
            there = Path(tmp).resolve().relative_to(DATA).as_posix()
            feed = Path(tmp) / "feed.psv"
            feed.write_text("\n".join("|".join(r) for r in [[n for n, _h in FIELDS], *self.rows]) + "\n", encoding="utf-8", newline="\n")
            # The engine marks events with the name of the table, so each solution has its own, and two can share a calendar.
            said = engine(program, login, [f"SET PATH DBF {there}", f"CREATE X64 {self.table} ({', '.join(f'{n} C({h})' for n, h in FIELDS)})",
                                           *([f"IMPORTSQL FILE {there}/feed.psv TO {self.table} DELIM PIPE"] if self.rows else []), f"USE {self.table}",
                                           f"GOOGLE PUT CAL CHECK CALENDAR {self.name}",
                                           f"GOOGLE PUT CAL{'' if self.rows else ' EMPTYOK'} CALENDAR {self.name}", "CLOSE ALL"], PRESS)
        words = told(said, login)
        if self.rows and not any(f"PUT CAL CHECK: {len(self.rows)} event(s)" in w for w in words):
            raise RuntimeError("The engine did not read the events as they are here, or the login did not work.\n" + "\n".join(words))
        done = re.search(r"GOOGLE PUT CAL: (.+?( \(new calendar\))?): (\d+ added, \d+ changed, \d+ removed, \d+ already right)$", said, re.M)
        if not done:
            raise RuntimeError("The calendar at Google may not be up to date. Press the button again when this is solved.\n" + "\n".join(w for w in words if "CHECK" not in w and not w.startswith("USER LOGIN")))
        return [f"Google calendar {self.name}{' (new)' if done[2] else ''}: {done[3]}"]


def ready(program):
    """Before the app opens with -Google: the login, the client and the sign-in at Google. Opens the browser when nobody is signed in. True when all is well."""
    login = member()
    if not login or wrong_login(login):
        print("-Google needs the name of a DotTalk++ member, and a password without && in it.")
        return False
    said = engine(program, login, ["GOOGLE STATUS"], 60)
    if "USER LOGIN: logged in as" not in said:
        print("\n  ".join(["The login did not work. The engine said:", *(told(said, login) or [said[-400:]])]))
        return False
    if not re.search(r"^ *client +: stored", said, re.M):
        print(f"This computer has no Google client yet. {GUIDE} shows how to make one, in parts 1 and 2. Then come back here.")
        return False
    if not re.search(r"^ *calendar +: allowed", said, re.M):
        print("Your browser opens at Google now. Sign in there, and leave the calendar box ticked.", flush=True)
        said = engine(program, login, ["GOOGLE AUTH FOR CAL"], 400)
        if "calendar permission given" not in said:
            print("\n  ".join(["The sign-in did not work. The engine said:", *told(said, login)]))
            return False
    who = re.search(r"sign-in +: (\S+@\S+?),|signed in as (\S+)", said)
    print(f"Google is ready{': ' + (who[1] or who[2]) if who else ''}. Nothing goes there until you press the button.")
    return True
