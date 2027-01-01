# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: letters of a solution: a form puts them in an outbox, and a person sends them
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution_work.py (put a letter in the outbox) and solution.py --send (a person goes through them)
"""The word send. Mail cannot be taken back, so a form never sends any. It writes a letter in the folder app/outbox, and there it waits:

    0001.txt            waits
    0001.sending        was being sent when something went wrong, so nobody knows whether it went
    sent/0001.txt       went, and says when
    aside/0001.txt      somebody decided that it should not go

outbox() shows each letter as it will go and asks a person. The mail itself goes by the engine's own SMTP command, which wants three things from that
person: mail settings on this computer, a login to DotTalk++, and the permission host.shell. None of them is kept here.
"""
from __future__ import annotations

import datetime as dt
import getpass
import os
import re
import subprocess
import sys
from pathlib import Path

from company_kit.steps import Refused

DATA = Path(__file__).resolve().parents[2]              # where the engine runs
ROOT = DATA.parents[1]
ADDRESS = re.compile(r"[A-Za-z0-9._+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+")
MADE_UP = re.compile(r"(^|\.)(example(\.(com|net|org))?|test|invalid|localhost)$", re.I)      # names that no mail server can have (RFC 2606)
LONGEST = 150


def one_line(text):
    """A subject the engine takes. It refuses \" and %, and reads & as the start of a name."""
    text = text.replace('"', "'").replace("%", " percent").replace("&", "and")
    return " ".join("".join(c if c.isprintable() else " " for c in text).split())


def plain(text):
    """Nothing in a letter may change what the person sees who is asked about it."""
    return "\n".join("".join(c if c.isprintable() else " " for c in line).rstrip() for line in text.strip().splitlines())


def parts_of(path):
    """A letter's address, subject and text."""
    head, _empty, text = path.read_text(encoding="utf-8").partition("\n\n")
    named = dict(line.partition(": ")[::2] for line in head.splitlines())
    return named["To"], named["Subject"], text


class Letters:
    """The letters of one form. They are drafts until the tables are written, so a form that is refused leaves none."""

    def __init__(self, folder):
        self.folder, self.made = Path(folder), []

    def add(self, to, subject, text):
        subject = one_line(subject)
        if not ADDRESS.fullmatch(to):
            raise Refused(f"{to} is no mail address")
        if not subject or len(subject) > LONGEST:
            raise Refused(f"A subject has 1 to {LONGEST} letters, and this one has {len(subject)}")
        self.folder.mkdir(parents=True, exist_ok=True)
        taken = [int(p.stem) for p in self.folder.rglob("*") if p.stem.isdigit()]
        while True:
            number = max(taken, default=0) + 1
            draft = self.folder / f"{number:04}.draft"
            try:
                with draft.open("x", encoding="utf-8", newline="\n") as f:
                    f.write(f"To: {to}\nSubject: {subject}\n\n{plain(text)}\n")
                break
            except FileExistsError:                     # another window of the app was first
                taken.append(number)
        self.made.append((draft, to))

    def finish(self):
        for draft, _to in self.made:
            draft.rename(draft.with_suffix(".txt"))
        out, self.made = [f"Letter {draft.stem} to {to} waits in the outbox" for draft, to in self.made], []
        return out

    def drop(self):
        for draft, _to in self.made:
            draft.unlink(missing_ok=True)


# ---------------------------------------------------------------- a person goes through the outbox
def mail_settings():
    """SMTP_USER and SMTP_PASS, or on Windows the entry in the Credential Manager that the project's other mail uses. None when there are none."""
    if os.environ.get("SMTP_USER") and os.environ.get("SMTP_PASS"):
        return os.environ["SMTP_USER"], os.environ["SMTP_PASS"]
    if os.name != "nt":
        return None
    sys.path.insert(0, str(ROOT / "tools" / "reports"))
    import report_notify
    user, word = report_notify.gmail_user(), report_notify.gmail_app_password()
    return (user, word) if user and word else None


def hand_over(program, login, mail, path, to, subject):
    """One letter to SMTP SEND. Returns went, not (it never reached the server's post) or unsure, and the engine's own words."""
    body = path.with_suffix(".body")
    body.write_text(parts_of(path)[2], encoding="utf-8", newline="\n")
    there = body.resolve()
    there = (there.relative_to(DATA) if there.is_relative_to(DATA) else there).as_posix()
    env = {**os.environ, "SMTP_USER": mail[0], "SMTP_PASS": mail[1], "DOTTALK_ALLOW_HOST_COMMANDS": "1", "DOTTALK_ALLOW_NETWORK": "1", "PYTHONUTF8": "1",
           "DOTTALK_SMTP_PYTHON": sys.executable, "DOTTALK_SMTP_PROBE": str(ROOT / "tools" / "notify" / "smtp_probe.py")}
    lines = [f"USER LOGIN {login[0]} {login[1]}".rstrip(), f"SMTP SEND FROM {there}{f' TO {to}' if to else ''} SUBJECT {subject}", "QUIT"]
    try:                                                # by a pipe, so that the password is in no file
        done = subprocess.run([str(program)], cwd=DATA, env=env, input="\n".join(lines) + "\n", capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120)
        said = done.stdout + "\n" + done.stderr
    except subprocess.TimeoutExpired as e:
        said = "LOGIN: OK\n(no answer in two minutes)" + str(e.stdout or "")
    finally:
        body.unlink(missing_ok=True)
    told = [line.strip(" .") for line in said.splitlines() if re.match(r"[ .]*(SMTP:|FAILED|AUTH FAILED|USER LOGIN:|\(no answer)", line)]
    if login[1]:
        told = [line.replace(login[1], "...") for line in told]
    return "went" if re.search(r"^SENT to ", said, re.M) else "unsure" if "LOGIN: OK" in said else "not", told


def shown(path, mail, to_me):
    to, subject, text = parts_of(path)
    print(f"\n---- letter {path.stem}\n  From:    {mail[0] if mail else '(no mail settings here)'}\n  To:      {to}{'   (this time to your own mailbox)' if to_me else ''}\n  Subject: {subject}\n")
    print("\n".join("  | " + line for line in text.rstrip("\n").split("\n")))
    return to, subject


def outbox(app, program, to_me=False, ask=input, secret=getpass.getpass):
    """Every letter that waits, one after another. Only y sends one. to_me: to the sender's own mailbox, as a trial, and the letter stays."""
    folder = Path(app) / "outbox"
    for path in sorted(folder.glob("*.sending")):
        print(f"Letter {path.stem} may have gone, or not: the last try broke off. Look in the sent mail. To try again, give {path} the ending .txt")
    for path in sorted(folder.glob("*.draft")):
        print(f"Letter {path.stem} belongs to a form that did not end well. It is not offered: {path}")
    waiting = sorted(folder.glob("[0-9]*.txt"))
    if not waiting:
        print("No letter waits in the outbox.")
        return 0
    mail, login, went = mail_settings(), None, 0
    print(f"{len(waiting)} letter{'' if len(waiting) == 1 else 's'} in the outbox.")
    for path in waiting:
        to, subject = shown(path, mail, to_me)
        if not mail:
            continue
        if MADE_UP.search(to.partition("@")[2]) and not to_me:
            print("  It stays here: nobody can have that address. It is for examples.")
            continue
        try:
            answer = ask("  Send it? y: yes   x: never, put it aside   q: stop   anything else: not now > ").strip().lower()
            if answer == "y" and not login:
                print("  Mail goes only for somebody who is logged in to DotTalk++.")
                login = (ask("  Your member name, such as member.somebody > ").strip(), secret("  Your password (it is not shown, and not kept) > "))
        except EOFError:                                # nobody is there to say yes
            print("\nNobody answers, so nothing is sent.")
            break
        if answer == "q":
            break
        if answer == "x":
            (folder / "aside").mkdir(exist_ok=True)
            path.rename(folder / "aside" / path.name)
            print("  Put aside.")
        if answer != "y":
            continue
        if not re.fullmatch(r"[\w.-]+", login[0]) or re.search(r"[\r\n]|&&", login[1]):
            print("  Not sent: that is no member name, or the password has && in it, which the engine cannot read here.")
            break
        if to_me:
            how, told = hand_over(program, login, mail, path, "", "[trial] " + subject)
            print(f"  It went to {mail[0]}, and the letter still waits." if how == "went" else "\n  ".join(["  It did not go, or nobody knows. The letter still waits. The engine said:", *told]))
            went += how == "went"
            if how != "went":
                break
            continue
        on_its_way = path.rename(path.with_suffix(".sending"))      # so a letter is never sent twice by mistake
        how, told = hand_over(program, login, mail, on_its_way, to, subject)
        if how == "went":
            (folder / "sent").mkdir(exist_ok=True)
            on_its_way.write_text(f"Sent: {dt.datetime.now():%Y-%m-%d %H:%M} from {mail[0]}\n" + on_its_way.read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
            on_its_way.rename(folder / "sent" / path.name)
            print("  Sent.")
            went += 1
            continue
        if how == "not":
            on_its_way.rename(path)
        print("\n  ".join(["  Not sent, and it still waits. The engine said:" if how == "not" else "  Nobody knows whether it went. Look in the sent mail. The engine said:", *told]))
        break
    if not mail:
        print("\nThey can go when this computer has mail settings: SMTP_USER and SMTP_PASS, or on Windows the entry x64base-gmail-smtp in the Credential Manager.")
    print(f"\n{went} sent, {len(list(folder.glob('[0-9]*.txt')))} waiting.")
    return 0
