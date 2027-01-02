"""What an app does when a button on an input form is pressed (gui/uidef/uidef_work.hpp says how the app asks).

No rule of a company is here. Each form is a step of the company's office (office.py and its own), the same ones its command line uses, and this
only hands it what was typed. It tells them two things they could not know: where the app's tables are, and that a form can be tried: then the step
is rehearsed and rolled back, and nothing is written.

A company's app/work/work.py makes a class from Desk with a line for each form, and calls main(). One dottalkpp program answers all the questions of
a step, through a pipe, so a step takes about a second. UIDEF_ENGINE names that program; the launcher sets it.
"""
from __future__ import annotations

import html
import os
import re
import subprocess
import sys
import time
import traceback
from collections import defaultdict
from pathlib import Path

from .app_maker import PRIVATE
from .steps import EngineCopy, Refused, as_day


class AppEngine(EngineCopy):
    """The app's data copy, through one dottalkpp program that stays open for the whole step."""

    def __init__(self, T, data, program, dbf, lmdb, only_try, sign_in=None):
        """sign_in: (the app's member list, who, their password). Then the tables ask x64base what that one may change (USER TABLE PROTECT)."""
        self.tables, self.only_try, self.wrote, self.count, self.beside = [t for t in T if t not in PRIVATE], only_try, False, 0, []   # beside: what is closed with it
        self.dbf, self.data_root = Path(dbf), Path(data)
        if not Path(program).is_file():
            raise Refused(f"The program that writes the tables is not at {program or '(UIDEF_ENGINE is empty)'}. Start the app with its launcher.")
        self.engine = subprocess.Popen([str(program)], cwd=data, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       text=True, encoding="utf-8", errors="replace", bufsize=1, env={**os.environ, **({"X64BASE_SECRET": sign_in[2]} if sign_in else {})})
        # When x64base does not take the name, the step finds that out too, and says it (members.py). Here it only means that nobody is signed in.
        first, _slash, acts = sign_in[1].partition("/") if sign_in else ("", "", "")
        lines = [f"SET PATH DATA {Path(sign_in[0]).as_posix()}", f"USER LOGIN {first} FROM ENV X64BASE_SECRET", *([f"USER AS {acts}"] if acts else []), f"SET PATH DATA {self.data_root.as_posix()}"] if sign_in else []
        lines += [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {lmdb}"]
        for area, table in enumerate(self.tables, 1):
            lines += [f"SELECT {area}", f"USE {table}"]
        said = self.run([*lines, "SET MODE SQL"], None)
        if (opened := sum("Opened " in line for line in said)) != len(self.tables):
            raise RuntimeError(f"only {opened} of the company's tables could be opened:\n" + "\n".join(said[-12:]))

    def run(self, lines, _tables):
        self.count += 1
        mark = f"=={self.count}==done=="
        try:
            self.engine.stdin.write("\n".join([*lines, f"ECHO {mark}"]) + "\n")
            self.engine.stdin.flush()
        except OSError:
            raise RuntimeError("the program that writes the tables stopped") from None
        out = []
        for line in self.engine.stdout:
            line = line.rstrip("\r\n")
            if line.endswith(mark):
                return out
            out.append(line)
        raise RuntimeError("the program that writes the tables stopped:\n" + "\n".join(out[-12:]))

    def write(self, statements):
        self._transaction(statements, "ROLLBACK")
        if not self.only_try:
            self._transaction(statements, "COMMIT")
            self.wrote = True

    def close(self):
        for other in self.beside:
            other.close()
        try:
            self.engine.stdin.close()
            self.engine.wait(20)
        except (OSError, subprocess.TimeoutExpired):
            self.engine.kill()


class OneAtATime:
    """Two windows of the app must not take the same number: the second waits until the first step is done."""

    def __init__(self, folder):
        self.path = Path(folder) / "busy"

    def __enter__(self):
        for _ in range(100):
            try:
                self.path.mkdir()
                return self
            except (FileExistsError, FileNotFoundError):                # not found: a backup is taking the place of the data this moment (backup.py)
                try:
                    if time.time() - self.path.stat().st_mtime > 600:   # left behind by a step that was cut off
                        return self
                except FileNotFoundError:
                    pass
                time.sleep(0.2)
        raise Refused("Another window of this app is busy with a step. Try again in a moment.")

    def __exit__(self, *_):
        try:
            self.path.rmdir()
        except OSError:
            pass


# ------------------------------------------------------------------ the forms
class Desk:
    who, secrets = "", {}           # who signed in to the app, with the password under "UIDEF_SECRET", and what was typed in secret boxes, each under its name
    firm, motto, color = "", "", "#1f5c45"      # the head of a paper
    fiction = ""                    # the first words under a paper: that the company is made up
    small = " PSAP is not affiliated with or endorsed by SAP SE."      # the last words under a paper
    free_text = ()                  # boxes a quote may be typed in. The others hold a key or a number

    @staticmethod
    def member_list(_data):
        """Where the app's own member list is, beside its data copy. None: the app has none."""
        return None

    def __init__(self, office, asked, papers):
        self.office, self.asked, self.papers, self.pages, self.day = office, asked, papers, [], None

    def __getitem__(self, name):
        return self.asked.get(name, "")

    def do(self, form):
        """The step of a form. Returns what it did, in lines."""
        step = self.steps(lambda: self.office.today(self.date("DAY"))).get(form)
        if not step:
            raise Refused(f"This app has no step {form}")
        return step()

    def date(self, name):
        try:
            return as_day(self[name]) if self[name] else None
        except ValueError:
            raise Refused(f"{self[name]} is not a day. Write it as 2026-01-15") from None

    def number(self, name, otherwise=None):
        try:
            return float(self[name]) if self[name] else otherwise
        except ValueError:
            raise Refused(f"{self[name]} is not a number") from None

    def goods(self, n):
        """The parts and quantities of a form with several: PART1 and QTY1, and so on."""
        out = []
        for i in range(1, n + 1):
            if part := self[f"PART{i}"]:
                qty = self.number(f"QTY{i}")
                if qty is None:
                    raise Refused(f"How many of {part}?")
                if part in dict(out):
                    raise Refused(f"{part} is on the form twice")
                out.append((part, qty))
        return out

    # ---- a paper, as a page to print
    def page(self, name, title, body, what):
        path = self.papers / f"{name}.html"
        self.papers.mkdir(parents=True, exist_ok=True)
        path.write_text(PAGE.format(title=html.escape(title), body=body, what=self.fiction + what, firm=html.escape(self.firm), motto=html.escape(self.motto), color=self.color, small=self.small), encoding="utf-8")
        self.pages.append(path)


def usd(v):
    return f"{'-' if v < -0.004 else ''}${abs(v):,.2f}"


def table(heads, rows, left=False):
    cells = lambda tag, row: "".join(f"<{tag}>{html.escape(str(c))}" for c in row)  # noqa: E731
    return f"<table class={'left' if left else 'money'}><tr>{cells('th', heads)}" + "".join(f"<tr>{cells('td', r)}" for r in rows) + "</table>"


PAGE = """<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>{title}</title>
<style>body{{font:15px/1.5 system-ui,sans-serif;color:#17251f;max-width:52rem;margin:2.5rem auto;padding:0 1rem}}
h1{{font-size:1.7rem;margin:0 0 1rem}} .firm{{border-bottom:3px solid {color};padding-bottom:.6rem;margin-bottom:1.5rem}} .firm b{{font-size:1.15rem}}
.two{{display:flex;justify-content:space-between;gap:2rem}} table{{border-collapse:collapse;width:100%;margin:1rem 0}} th{{text-align:left;border-bottom:2px solid #17251f}}
th,td{{padding:.35rem .5rem;vertical-align:top}} td{{border-bottom:1px solid #cdd8d2}} .money th:not(:first-child),.money td:not(:first-child),.ends td:last-child{{text-align:right;font-variant-numeric:tabular-nums}}
.ends{{width:20rem;margin-left:auto}} .big{{font-weight:700}} small{{color:#4a5a53}} @media print{{body{{margin:0}}}}</style>
<div class=firm><b>{firm}</b><br>{motto}</div>
<h1>{title}</h1>{body}<p><small>{what}{small}</small></html>
"""


def books(office):
    """What the step put in the books, account by account."""
    entry = getattr(office, "entry", None)
    if not entry or not entry.rows["ENTRY_LINES"]:
        return []
    at = {c[0]: i for i, c in enumerate(office.T["ENTRY_LINES"]["cols"])}
    total = defaultdict(float)
    for r in entry.rows["ENTRY_LINES"]:
        total[r[at["ACCOUNT"]]] += r[at["AMOUNT"]]
    names = dict(office.ask("SELECT ACCOUNT, NAME FROM ACCOUNTS"))
    lines = [f"  {names[a]:<44}{v:>14,.2f}" for a, v in sorted(total.items()) if abs(v) > 0.004]
    return ["", "In the books:"] + lines if lines else []


def main(desk, office, data_root) -> int:
    """One press of a button. desk: the company's Desk; office: its Office; data_root: the folder the engine runs in."""
    if len(sys.argv) != 3:
        print("work.py <request> <answer>. The app runs this, not a person")
        return 2
    request, answer = map(Path, sys.argv[1:])
    asked = dict(line.partition("=")[::2] for line in request.read_text(encoding="utf-8").splitlines() if "=" in line)
    form, only_try, data = asked.pop("form"), asked.pop("try") == "1", None
    lmdb = Path(asked.pop("lmdb"))
    # passwords come beside the request, and no program of this step gets them but the two dottalkpp that check them
    desk.who, desk.secrets = os.environ.pop("UIDEF_WHO", ""), {k.removeprefix("UIDEF_SECRET_"): os.environ.pop(k) for k in list(os.environ) if k.startswith("UIDEF_SECRET")}
    # a box holds a key, a name or a number: nothing the SQL below could take for its own
    if any("'" in v for k, v in asked.items() if k not in (*desk.free_text, "dbf")):
        raise SystemExit("a key has no quote in it")
    try:
        with OneAtATime(request.parent):
            if not request.exists():
                raise Refused("A backup was put back while this step waited. Look at the lists first, then do it again")
            data = AppEngine(office.T, data_root, os.environ.get("UIDEF_ENGINE", ""), asked.pop("dbf"), lmdb, only_try,
                             (room, desk.who, desk.secrets.get("UIDEF_SECRET", "")) if (room := desk.member_list(lmdb)) and desk.who and re.fullmatch(r"[a-z0-9_./]+", desk.who) else None)
            at_work = office(data)
            form_desk = desk(at_work, asked, lmdb / "papers")
            said = form_desk.do(form)
            entry = getattr(at_work, "entry", None)
            day = [f"Dated {entry.day}"] if entry and entry.day else []
            wrote = [x for x in said if x.startswith("wrote ")]
            text = [x for x in said if not x.startswith("wrote ")] + books(at_work) + [""] + day
            if only_try and entry:
                text = ["Only tried. Nothing was written. It would do this:", ""] + text
            elif wrote:
                text += ["W" + x[1:] for x in wrote]
            text += [f"OPEN {p}" for p in form_desk.pages]
            first = "OK"
    except Refused as no:
        first, text = "NO", [f"Not done: {no}", "Nothing was written."]
    except Exception as wrong:  # noqa: BLE001  (whatever it is, the form must say it)
        traceback.print_exc()
        sure = "Nothing was written." if data and not data.wrote else "Look at the lists before you do it again."
        first, text = "WRONG", ["Something went wrong. " + sure, "", str(wrong)]
    finally:
        if data and hasattr(data, "engine"):
            data.close()
    part = answer.with_suffix(".part")
    part.write_text("\n".join([first, *text]) + "\n", encoding="utf-8")
    os.replace(part, answer)
    return 0
