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
"""No form of Cascade V2 asks who approves: it is whoever said who they are (cascade_rights.py). The tests of the other modules still name that person beside the boxes.

    signed_in(home, form, fields)   takes the name out of the fields, and makes that person the one who is signed in
    EVERYBODY                       gives everybody every right. Who may do what is tested in cascade_roles_test.py, and the others test their own module
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "dottalkpp/data/systems/cascade_erp/v2/work"))
from work import user_here  # noqa: E402

NAMED = {"APPROVE": "WHO", "FINISH": "WHO", "CREDIT": "WHO", "ADJUST": "WHO", "HIRE": "BY", "CHANGE": "BY", "TIMEOFF": "BY", "TIMEOK": "BY", "LEFT": "BY", "PAYDAY": "BY"}
# who does the others. Two people, where one may not do both. 1, the president, does all the rest
DOES = {"REQUEST": 14, "INVOICE": 14, "PAYWORK": 14, "RESULTS": 14, "COUNTED": 13, "BACK": 13}
EVERYBODY = [("INSERT INTO CASCADE_Person_Roles (Employee_ID, Role_ID, From_Date, For_Employee_ID, By_Employee_ID, Active) VALUES " + ", ".join(f"({n}, 1, '2000-01-01', 0, 1, 1)" for n in range(2, 17)), 15)]


def sign(home, who):
    card = Path(home) / "data/signed_in" / f"{user_here()}.txt"
    card.parent.mkdir(parents=True, exist_ok=True)
    card.write_text(f"{who}\n", encoding="utf-8")


def signed_in(home, form, fields):
    fields = dict(fields)
    sign(home, fields.pop(NAMED[form], 1) if form in NAMED else DOES.get(form, 1))
    return fields
