# @dottalk.file v1
# subsystem: company_kit
# layer: tool
# owns: an app's people in x64base's own security: sign-in, roles and rights, in a member list of the app's own
# project: project.x64base.runtime
# lane: AIF-045, AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_signed_in.py
"""An app does not check a password or keep a right itself. It asks dottalkpp's USER commands (src/identity, AIF-045).

  THE LIST     is the app's own, in <the app's data copy>/members: the same ten tables as the house's member list, and never that one. So made-up people of a sample are no members of
               the house, and nobody of an app gets a right outside it. Every start checks that dottalkpp is at the app's list before it asks anything.
  NAMES        for an app "cascade": members member.cascade.<x>, roles role.cascade.<x>, rights cascade.<x>. Whoever has the right cascade.roles gives its roles (include/identity/app_roles.hpp).
  A PASSWORD   goes to dottalkpp in its environment (FROM ENV), so it is in no command line, no script, no log and no file. What is kept is its Argon2id hash, by dottalkpp.
  THE OWNER    of the list is x64base's member.derald, with a password of its own here. That one can act as anybody, and the app says so in its log.

It reads only the English details of the answers, which dottalkpp does not translate, and the lines of USER ROLE SHOW.
"""
from __future__ import annotations

import datetime as dt
import math
import os
import re
import subprocess
from pathlib import Path

from .steps import Refused

OWNER = "member.derald"
CODE = re.compile(r"\b[A-Z2-9]{5}-[A-Z2-9]{5}\b")
SHORTEST, LONGEST_LOAN = 8, 93 * 24          # letters of a password, hours (kMinRemotePasswordLen, kLongestLoan)


def good_password(word):
    if len(word) < SHORTEST or not all(33 <= ord(c) < 127 for c in word):
        raise Refused(f"A password has at least {SHORTEST} letters, figures or signs of an ordinary keyboard, and no blank")
    return word


def slug(text):
    return re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")


def hours(first, last):
    """Until the end of a day. x64base counts from this moment, and a sample's books can be in another year: then it is as long, from today."""
    now = dt.datetime.now()
    end = last if last >= now.date() else now.date() + (last - first)
    return max(1, math.ceil((dt.datetime.combine(end, dt.time()) + dt.timedelta(1) - now).total_seconds() / 3600))


class Members:
    """One dottalkpp that does nothing else. secrets: {name: password}, for FROM ENV."""

    def __init__(self, app, program, data_root, folder, secrets=()):
        self.app, self.folder, self.count, self.seen = app, Path(folder), 0, None
        self.engine = None
        self.start = lambda: subprocess.Popen([str(program)], cwd=data_root, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace", bufsize=1,
                                              env={**os.environ, **{f"X64BASE_{k}": v for k, v in dict(secrets).items()}})

    def there(self):
        return (self.folder / "metadata/identity/SYSUSER.dbf").is_file()

    def lines(self, *commands):
        if self.engine is None:
            self.engine = self.start()
            plain = lambda s: s.replace("\\", "/").casefold()  # noqa: E731
            said = self.lines(f"SET PATH DATA {self.folder.as_posix()}", "USER STORE")
            if not any(plain((self.folder / "metadata/identity").as_posix()) in plain(x) for x in said):
                self.close()
                raise RuntimeError("dottalkpp did not go to this app's member list, so it was not asked anything:\n" + "\n".join(said[-8:]))
        self.count += 1
        mark, out = f"=={self.count}==members==", []
        self.engine.stdin.write("\n".join([*commands, f"ECHO {mark}"]) + "\n")
        self.engine.stdin.flush()
        for line in self.engine.stdout:
            line = re.sub(r"^(\. ?)+", "", line.rstrip("\r\n"))
            if line.endswith(mark):
                return out
            out.append(line)
        raise RuntimeError("dottalkpp stopped while it was asked about the members:\n" + "\n".join(out[-8:]))

    def tell(self, command, *good):
        """Does it, or says why not. good: words of the answer, one of which means that it worked."""
        self.seen = None
        said = "\n".join(x for x in self.lines(command) if x)
        if not any(g in said for g in good):
            raise Refused("x64base says no: " + (said.partition(": ")[2] or said or "no answer").removeprefix("refused: "))
        return said

    def close(self):
        if self.engine is not None:
            try:
                self.engine.stdin.close()
                self.engine.wait(20)
            except (OSError, subprocess.TimeoutExpired):
                self.engine.kill()
            self.engine.stdout.close()
            self.engine = None

    # ---- names
    def member(self, x):
        return f"member.{self.app}.{x}"

    def role(self, x):
        return f"role.{self.app}.{slug(x)}"

    def right(self, x):
        return f"{self.app}.{slug(x)}"

    # ---- signing in
    def sign_in(self, who, secret="SECRET"):
        """who: a member, or the owner and a member they act as, with / between. Refused when x64base does not take it."""
        first, _slash, acts = who.partition("/")
        said = "\n".join(self.lines(f"USER LOGIN {first} FROM ENV X64BASE_{secret}"))
        if "setup code accepted" in said:
            raise Refused("That is a setup code. Choose your own password with it, in the two boxes for a new one")
        if "(bootstrap" in said or f"logged in as {first}" not in said:         # never without a password
            raise Refused("x64base does not know that name with that password" if "authentication failed" in said or "no credential" in said or "unknown member" in said
                          else "x64base does not let you in: " + said.partition(": ")[2])
        if acts:
            self.tell(f"USER AS {acts}", f"acting as {acts}")

    def new_password(self, who, secret="NEW"):
        self.tell(f"USER PASSWD {who} FROM ENV X64BASE_{secret}", "password set")

    def redeem(self, who, code, secret="NEW"):
        """The first password, with a setup code. False when it is no code for that member."""
        code = re.sub(r"[\s-]", "", code).upper()
        if not re.fullmatch(r"[A-Z2-9]{10}", code):
            return False
        said = "\n".join(self.lines(f"USER REDEEM {who} {code} FROM ENV X64BASE_{secret}"))
        if "has expired" in said:
            raise Refused("That setup code is too old. Ask for a new one")
        return "password set" in said

    def invite(self, who):
        """A setup code for 72 hours. What somebody had before, a password too, ends."""
        return CODE.search(self.tell(f"USER INVITE {who} HOURS 72", "setup code issued"))[0]

    # ---- who may do what
    def show(self):
        """What counts at this moment: (rights {(role, right)}, held {(member, role)}, lent {(member, role, by whom)})."""
        if self.seen is None:
            may, has, lent = set(), set(), set()
            for words in (line.split() for line in self.lines(f"USER ROLE SHOW {self.app}")):
                if words[:1] == ["may"] and len(words) == 3:
                    may.add((words[1], words[2]))
                elif words[:1] == ["has"] and len(words) in (3, 5):
                    has.add((words[1], words[2]))
                elif words[:1] == ["lent"] and len(words) == 7:
                    lent.add((words[1], words[2], words[4]))
            self.seen = may, has, lent
        return self.seen

    def can(self, who, right):
        """x64base's own last word."""
        return any(re.search(r": ALLOW\b", x) for x in self.lines(f"USER CAN {self.right(right)} FOR {who}"))

    def add(self, who):
        if not self.known(who):
            self.tell(f"USER ADD {who} HUMAN {self.role('person')}", "admitted member", "already exists")

    def known(self, who):
        return (who, self.role("person")) in self.show()[1]

    def give(self, role, who, hours=0):
        self.tell(f"USER ROLE GIVE {self.role(role)} TO {who}" + (f" HOURS {hours}" if hours else ""), "gave '", "already has '")

    def lend(self, role, who, hours, lender):
        if hours > LONGEST_LOAN:
            raise Refused("That ends too long from now. x64base lends a role for 93 days at most")
        self.tell(f"USER ROLE LEND {self.role(role)} TO {who} HOURS {hours} FOR {lender}", "' lends '")

    def take(self, role, who, lent=False):
        self.tell(f"USER ROLE TAKE {self.role(role)} FROM {who}" + (" LENT" if lent else ""), "took '", "does not have '")

    def allow(self, role, right, on=True):
        self.tell(f"USER ROLE {'ALLOW' if on else 'DISALLOW'} {self.role(role)} {self.right(right)}", "may now '", "may no longer '", "already has '", "does not have '")

    def add_role(self, role, name):
        self.tell(f"USER ROLE ADD {self.role(role)} " + re.sub(r"[^A-Za-z0-9 ,.-]+", " ", name), "added role", "already present")

    def protect(self, table, right):
        """From now on only who has the right changes that table, in x64base's commands."""
        self.tell(f'USER TABLE PROTECT "{Path(table).as_posix()}" CHANGE {self.right(right)}', "protected: changing it takes")

    def not_protected(self, tables):
        """Those of {table: right} that x64base does not keep for that right, or not for this list."""
        said = [x for x in self.lines(*(f'USER TABLE SHOW "{Path(t).as_posix()}"' for t in tables)) if x.startswith("USER TABLE: ")]
        if len(said) != len(tables):
            raise RuntimeError("dottalkpp did not answer for every table:\n" + "\n".join(said[-8:]))
        return [t for (t, right), x in zip(tables.items(), said) if f": change {self.right(right)};" not in x]

    def add_right(self, right, great=False):
        self.tell(f"USER PERM ADD {self.right(right)} {'HIGH' if great else 'MEDIUM'}", "added permission", "already")

    def begin(self, rights, roles):
        """A new list: its owner's password (X64BASE_OWNER), the rights [(name, a great one?)] and the roles {name: (words, [right])}. Whoever calls it stays signed in as the owner."""
        self.tell("USER STORE INIT", "new member list")
        self.lines(f"USER LOGIN {OWNER}")
        self.new_password(OWNER, "OWNER")
        for right, great in sorted(rights, key=lambda r: slug(r[0]) != "roles"):        # an app begins with <app>.roles
            self.add_right(right, great)
        self.add_role("person", "Somebody who can sign in")
        for role, (words, can) in roles.items():
            self.add_role(role, words)
            for right in can:
                self.allow(role, right)
