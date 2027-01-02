#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: the check that the sample apps' shared words all go through app_messages.csv
# project: project.x64base.gui
# lane: AIF-120, AIF-201
# owner: member.derald
# status: experimental
"""List the words of the sample apps that are still fixed in the code.

The desktop apps say a text with tr() or trw() (gui/uidef/uidef_words.hpp), the web page with
t() (gui/web/lib/words.js), or word() for one that is said later. Three things are wrong, each with its file and line:

  not in the table   the text is said, but app_messages.csv has no row for it
  not used           a row whose English is nowhere in the code or in a HOUSE table
  fixed in the code  a sentence, a label or a tooltip that goes round tr() and t()

What is English on purpose is in MAKERS (whole files) and ENGLISH (single texts), with the reason.
It reads text, not C++: a label built from single words outside a wx call is not seen.
"""
from __future__ import annotations

import csv
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORDS = ROOT / "dottalkpp/data/messaging/app_messages.csv"
APPS = ROOT / "dottalkpp/data/apps"
CPP = ROOT / "gui/uidef"
WEB = ROOT / "gui/web"

# What the house app is built from; a file here that does not exist is a mistake too.
CPP_FILES = """ui_text_settings.cpp ui_text_settings.hpp uidef_data.hpp uidef_data_local.cpp uidef_data_server.cpp uidef_dot.cpp uidef_dot_rules.cpp
uidef_form.cpp uidef_grid.cpp uidef_look.cpp uidef_words_wx.hpp uidef_menu.cpp uidef_menu_rules.cpp uidef_paper.cpp uidef_record.cpp
uidef_rules.hpp uidef_sql_literal.hpp uidef_work.cpp uidef_work_rules.cpp wx_host.cpp""".split()

# English on purpose, whole files: what they say beside tr() and t() is about a row of an app's own
# tables, for the person who makes the app, or about how a program was started.
MAKERS = {
    "uidef_menu_rules.cpp": "rows of the menu table to fix",
    "uidef_work_rules.cpp": "rows of the table of work forms to fix",
    "uidef_dot_rules.cpp": "rows that name a Dot program to fix",
    "uidef_data_server.cpp": "how the program was started, and its log",
    "api.js": "the address for programs", "route.js": "the address for programs (the page's own routes use t)",
    "apps.js": "how the web page was started", "connection.js": "how the web page was started; visitors of the public page do not see it",
    "public.js": "how the web page was started", "menu.js": "rows of the menu table to fix",
    "prefs.js": "rows of the table of preferences to fix", "region.js": "rows of the table of regions to fix",
    "screens.js": "rows of the table of screens to fix", "theme.js": "rows of the table of themes to fix",
}

# English on purpose, single texts; * at the end: any text that starts so.
ENGLISH = {
    # For the person who makes the app, or a build that no house app is.
    "a view takes only FIELD = value as its filter: ": "", "the SELECT produced no result": "", "it has no column ": "", " to follow by": "",
    "Editing needs the root build (cascade_app).": "", "Deleting rows needs the root build (cascade_app).": "", "Adding rows needs the root build (cascade_app).": "",
    "uidef::grid::rebind: grid has no provider; bind() it first": "",
    "No app was named. Start it with *": "before the app's row, and so its language, is known", 'There is no app "': "the same",
    "\n\nThe app uses its built-in menus.": "", "this app has no action named ": "",
    "The database has no table ${*": "", "The screens in ${real} can't be used: *": "", "The database has no menu table *": "", "This app names no menu table.": "",
    # Read, not said.
    "INSERT refused -- ": "what the engine says", ": a value is required": "the same", "would repeat unique key ": "the same", ", already held by ": "the same",
    "/.exec(e.message)*": "a pattern", "SELECT ... FROM ...": "SQL", "SQL": "", "NULL": "", "Ctrl+Enter": "a key",
    "<!DOCTYPE html>*": "HTML", '"><head><meta *': "HTML", "</title>*": "HTML", "input, textarea": "CSS", "{ const kept *": "JavaScript",
}

CALL = {"cpp": re.compile(r"\b(?:tr|trw)\("), "js": re.compile(r"(?<![\w.])t(?:\.parts)?\(|\(await speech\(\)\)\(|(?<![\w.])word\(")}
LITERAL = {"cpp": re.compile(r'"((?:[^"\\\n]|\\.)*)"'), "js": re.compile(r"'((?:[^'\\\n]|\\.)*)'|\"((?:[^\"\\\n]|\\.)*)\"|`((?:[^`\\]|\\.)*)`")}
SENTENCE = re.compile(r"[A-Za-z']{2,}[,;:]? (?:[a-z']+|[A-Z][a-z]+)\b")
# A label in a call that shows it, in one word too.
SHOWS = re.compile(r"\b(?:SetLabel|SetTitle|SetToolTip|SetStatusText|SetHint|wxStaticText|wxButton|wxCheckBox|wxDialog|wxFrame|Append\w*|AddTool|SetName)\([^;]*?\"([A-Z][a-z]+[^\"]*)\"|\b(?:button|label|item|head|line)\(\"([A-Z][a-z]+[^\"]*)\"")
JSX = re.compile(r"(?<!=)>([^<>{}=;()`]*[A-Za-z]{2,}[^<>{}=;()`]*)(?=<|\{)|(?<=\})([^<>{}=;()`]*[A-Za-z]{2,}[^<>{}=;()`]*)(?=</)|\b(?:title|aria-label|placeholder|label|empty|alt)=\"([^\"]*[A-Za-z]{2,}[^\"]*)\"")


# What is written for the log of the program, not in a window.
LOG = re.compile(r"\b(?:std::)?(?:cerr|cout|clog|fprintf|wxLog\w*)\b|\bsay\($")


def without_comments(text: str, kind: str) -> str:
    """The same text with comments as spaces, so that places stay places."""
    pattern = r'"(?:[^"\\\n]|\\.)*"|//[^\n]*|/\*.*?\*/' if kind == "cpp" else r"'(?:[^'\\\n]|\\.)*'|\"(?:[^\"\\\n]|\\.)*\"|`(?:[^`\\]|\\.)*`|(?<![:\\])//[^\n]*|/\*.*?\*/"
    return re.sub(pattern, lambda m: re.sub(r"[^\n]", " ", m[0]) if m[0].startswith("/") else m[0], text, flags=re.S)


def plain(literal: str) -> str:
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m[1], m[1]), literal)


def first_argument(text: str, start: int, kind: str) -> int:
    """Where the first argument that starts at `start` ends."""
    depth, at = 0, start
    while at < len(text):
        quoted = LITERAL[kind].match(text, at)
        if quoted:
            at = quoted.end()
            continue
        c = text[at]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return at
            depth -= 1
        elif c == "," and depth == 0:
            return at
        at += 1
    return at


def literals(text: str, kind: str, start: int = 0, end: int | None = None):
    """(place, text) of each literal; C++ literals that stand together are one."""
    end = len(text) if end is None else end
    last = None
    for m in LITERAL[kind].finditer(text, start, end):
        said = plain(next(g for g in m.groups() if g is not None))
        if kind == "cpp" and last and not text[last[2]:m.start()].strip():
            last = (last[0], last[1] + said, m.end())
            continue
        if last:
            yield last[:2]
        last = (m.start(), said, m.end())
    if last:
        yield last[:2]


def read(path: Path, kind: str):
    """What a file says through tr() or t(), and its literals that go round it: lists of (line, text)."""
    text = without_comments(path.read_text(encoding="utf-8"), kind)
    line = lambda at: text.count("\n", 0, at) + 1
    said, inside = [], []
    for call in CALL[kind].finditer(text):
        end = first_argument(text, call.end(), kind)
        inside.append((call.start(), end))
        for at, words in literals(text, kind, call.end(), end):
            if not re.search(r"[=!]==?\s*$", text[:at][-6:]):
                said.append((line(at), words))
    covered = lambda at: any(a <= at < b for a, b in inside)
    loose = [(line(at), words) for at, words in literals(text, kind) if not covered(at) and SENTENCE.search(words) and words not in ('use client', 'use server') and not (text[at] == '`' and not SENTENCE.search(re.sub(r'\$\{[^`]*\}', '', words))) and not LOG.search(text[text.rfind(';', 0, at) + 1:at])]
    shown = []
    for m in (SHOWS if kind == "cpp" else JSX if path.suffix == ".jsx" else re.compile(r"(?!)")).finditer(text):
        group = next(i for i, g in enumerate(m.groups(), 1) if g is not None)
        words = " ".join(m[group].split())
        if not covered(m.start(group)) and re.search(r"[A-Za-z]{2,}", words):
            shown.append((line(m.start(group)), words))
    everything = [words for _, words in literals(text, kind)]
    return said, sorted(loose), shown, everything


def column(table: str, name: str) -> list[str]:
    with (APPS / table).open(encoding="utf-8", newline="") as handle:
        return [row[name] for row in csv.DictReader(handle)]


def from_tables() -> dict[str, str]:
    """The texts of the HOUSE tables that the apps show: { text: where }."""
    out = {words: "HOUSE_Prefs.csv" for name in ("Caption", "Unset", "Message") for words in column("HOUSE_Prefs.csv", name) if words}
    for choices in column("HOUSE_Prefs.csv", "Choices"):
        out |= {c.partition("=")[2].strip(): "HOUSE_Prefs.csv" for c in choices.split(";") if "=" in c}
    for table in ("HOUSE_Themes.csv", "HOUSE_Regions.csv"):
        out |= {title: table for title in column(table, "Title")}
    return out


def files() -> list[tuple[Path, str]]:
    web = [p for folder in ("lib", "components", "app") for p in sorted((WEB / folder).rglob("*.js*"))]
    return [(CPP / name, "cpp") for name in CPP_FILES] + [(p, "js") for p in web if not p.name.startswith("generated_")]


def main() -> int:
    with WORDS.open(encoding="utf-8", newline="") as handle:
        have = {row["en-US"] for row in csv.DictReader(handle)}
    wrong, used, english = [], set(), set()
    for words, table in from_tables().items():
        used.add(words)
        if words not in have:
            wrong.append(f"{table}: not in the table: {words}")
    for path, kind in files():
        name = path.relative_to(ROOT).as_posix()
        said, loose, shown, everything = read(path, kind)
        said = [(line, words) for line, words in said if words]
        loose = shown if path.name in MAKERS else shown + [(line, words) for line, words in loose if words not in have]
        used |= {w for _, w in said}
        # A text kept in a list and said later has to be somewhere as a whole.
        used |= {w for w in everything if w in have}
        wrong += [f"{name}:{line}: not in the table: {words}" for line, words in said if words not in have]
        for line, words in loose:
            reason = next((text for text in ENGLISH if words == text or text.endswith("*") and words.startswith(text[:-1])), None)
            english |= {reason} - {None}
            if reason is None:
                wrong.append(f"{name}:{line}: fixed in the code: {words}")
    wrong += [f"{WORDS.relative_to(ROOT).as_posix()}: not used: {words}" for words in sorted(have - used)]
    wrong += [f"tools/gui/check_app_words.py: no such English text any more: {text}" for text in ENGLISH if text not in english]
    names = {path.name for path, _ in files()}
    wrong += [f"tools/gui/check_app_words.py: no such file: {name}" for name in MAKERS if name not in names]
    print("\n".join(wrong), end="\n" if wrong else "")
    print(f"check_app_words: {'FAILED, ' + str(len(wrong)) + ' to look at' if wrong else 'OK'}: {len(have)} texts")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
