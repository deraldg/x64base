#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: how the tests of Cascade V2's modules say who presses a button
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: gui/uidef/cascade_*_test.py
"""No form of Cascade V2 asks who approves: it is whoever signed in (cascade_rights.py). The tests of the other modules still name that person beside the boxes.

    signed_in(home, form, fields)   takes the name out of the fields, and makes that person the one who is signed in. The first time it sets up x64base's member list of that data
                                    folder, by the app's own form, with the roles its tables hold then. The passwords are drawn for each run, and the tests act as people the
                                    way x64base's owner can. So no test needs the house's member list, and none can reach it
    by_hand(home)                   for AppEngine, when a test itself writes into a table that x64base keeps
    EVERYBODY                       gives everybody every right. Who may do what is tested in cascade_roles_test.py, and the others test their own module
"""
import os
import secrets
import subprocess
import sys
from pathlib import Path

WORK = Path(__file__).resolve().parents[2] / "dottalkpp/data/systems/cascade_erp/v2/work/work.py"
OWNERS, MINE = secrets.token_urlsafe(12), secrets.token_urlsafe(12)

NAMED = {"APPROVE": "WHO", "FINISH": "WHO", "CREDIT": "WHO", "ADJUST": "WHO", "HIRE": "BY", "CHANGE": "BY", "TIMEOFF": "BY", "TIMEOK": "BY", "LEFT": "BY", "PAYDAY": "BY"}
# who does the others. Two people, where one may not do both. 1, the president, does all the rest
DOES = {"REQUEST": 14, "INVOICE": 14, "PAYWORK": 14, "RESULTS": 14, "COUNTED": 13, "BACK": 13}
EVERYBODY = [("INSERT INTO CASCADE_Person_Roles (Employee_ID, Role_ID, From_Date, For_Employee_ID, By_Employee_ID, Active) VALUES " + ", ".join(f"({n}, 1, '2000-01-01', 0, 1, 1)" for n in range(2, 17)), 15)]


def press(home, form, only_try=0, fields=(), **typed):
    """A button, as the app presses it. typed: what is in the secret boxes. (first line, the rest)"""
    home = Path(home)
    request, answer = home / "request.txt", home / "answer.txt"
    request.write_text("".join(f"{k}={v}\n" for k, v in {"form": form, "try": only_try, "dbf": (home / "data/dbf").as_posix(), "lmdb": (home / "data").as_posix(), **dict(fields)}.items()), encoding="utf-8")
    answer.unlink(missing_ok=True)
    subprocess.run([sys.executable, "-I", str(WORK), str(request), str(answer)], capture_output=True, timeout=300, env={**os.environ, **{f"UIDEF_SECRET_{k}": v for k, v in typed.items()}})
    first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
    return first, rest


def set_up(home, who=1):
    return press(home, "MEMBERS", fields=dict(WHO=who), PASSWORD=MINE, PASSWORD2=MINE, OWNERS=OWNERS, OWNERS2=OWNERS)


def sign(home, who):
    if not (Path(home) / "data/members").is_dir():
        first, rest = set_up(home)
        assert first == "OK", rest
    os.environ.update(UIDEF_WHO=f"member.derald/member.cascade.e{who}", UIDEF_SECRET=OWNERS)


def by_hand(home):
    """Who a test is when it changes a table without a form: the president, once there is a member list. Then x64base keeps most tables (PROTECTED in cascade_rights.py)."""
    room = Path(home) / "data/members"
    return (room, "member.derald/member.cascade.e1", OWNERS) if room.is_dir() else None


def signed_in(home, form, fields):
    fields = dict(fields)
    sign(home, fields.pop(NAMED[form], 1) if form in NAMED else DOES.get(form, 1))
    return fields
