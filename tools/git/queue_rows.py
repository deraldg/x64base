#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: changing coordination/DEV_QUEUE.csv by row: joining two branches' edits, and writing the rows a pull request asks for in its body
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: imported by tools/git/pr_batch.py
# invoked_by: tools/git/pr_batch.py
"""
Row-level edits of coordination/DEV_QUEUE.csv for a batch of pull requests
(owner "Start with batches", 2026-12-22 PT).

51 of the 83 pull requests merged on 2026-12-22 PT edited that file, and git
compares lines, so two of them that touch neighbouring rows clash although
neither changed the other's row. Here a row is the unit.

join()         a three-way join of two versions, keyed by ITEM.
join_added()   the same for the tables where every lane adds a row at the end,
               such as the portal search map: theirs may add rows, and may
               change the text of a row that ours left alone.
apply_body()   the rows a pull request asks for in its body, so it need not
               edit the file:

    Item: DQ-0012                     the item is done when this merges

    ```dev-queue
    ITEM,TITLE,KIND,LANE,PRIORITY,SIZE,DEPENDS
    NEW-1,"Read the memo file",feature,AIF-212,P3,M,
    NEW-2,Write the memo file,feature,AIF-212,P3,M,NEW-1
    DQ-0271,,,,P2,,
    ```

  The first line names the columns used. NEW, or NEW-1, NEW-2 when one row
  refers to another, becomes the next free number. For an existing item a blank
  cell means "leave it as it is".

Lines that do not change are kept byte for byte. A change that cannot be made
raises Clash with a sentence a person can act on; nothing is guessed.
"""
from __future__ import annotations

import csv
import difflib
import importlib.util
import io
import re
import sys
from pathlib import Path

_HERE = Path(__file__).resolve().parent


def _load(name: str):
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, _HERE / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


dq = _load("dev_queue")

BLOCK = re.compile(r"^```dev-queue[ \t]*\r?\n(.*?)^```[ \t]*\r?$", re.DOTALL | re.MULTILINE)
NEW = re.compile(r"^NEW(?:-\d+)?$")


class Clash(Exception):
    """Two changes that need a person."""


def split(text: str) -> tuple[str, dict[str, str]]:
    """(header line, ITEM -> its line), in file order. One row is one line."""
    lines = text.splitlines()
    if not lines or lines[0].split(",")[0] != "ITEM":
        raise Clash("DEV_QUEUE.csv does not start with its header line")
    rows: dict[str, str] = {}
    for line in lines[1:]:
        if not line.strip():
            continue
        cells = next(csv.reader([line], strict=True), [""])
        if cells[0] in rows:
            raise Clash(f"{cells[0]} is in DEV_QUEUE.csv twice")
        rows[cells[0]] = line
    return lines[0], rows


def join(base: str, ours: str, theirs: str) -> str:
    """ours plus what theirs changed since base."""
    (_, b), (head, o), (head_t, t) = split(base), split(ours), split(theirs)
    if head != head_t:
        raise Clash("the columns of DEV_QUEUE.csv differ")
    out = dict(o)
    for item in list(b) + [i for i in t if i not in b]:
        was, mine, new = b.get(item), o.get(item), t.get(item)
        if new == was or new == mine:
            continue
        if mine != was:
            raise Clash(f"{item} is a new item in both, with different text: one needs another number"
                        if was is None else f"both change the row of {item}")
        if new is None:
            del out[item]
        else:
            out[item] = new
    return "\n".join([head, *out.values()]) + "\n"


def join_added(base: str, ours: str, theirs: str) -> str:
    """ours plus the table rows theirs adds or rewords; the first cell names a row."""
    def key(row: str) -> str:
        return row.split("|")[1].strip()

    b, out, t = base.split("\n"), ours.split("\n"), theirs.split("\n")
    known = set(b)
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, b, t, autojunk=False).get_opcodes():
        if op == "equal":
            continue
        was, rows = b[i1:i2], t[j1:j2]
        if not all(r.startswith("|") for r in was + rows) or not i2:
            raise Clash("more than table rows changed")
        above = b[i1 - 1]
        for old in was:
            now = [r for r in rows if key(r) == key(old)]
            if len(now) != 1:
                raise Clash(f"the row for {key(old)[:60]} was removed or renamed")
            if out.count(old) != 1:
                raise Clash(f"both change the row for {key(old)[:60]}")
            above = now[0]
            out[out.index(old)] = above
            rows.remove(above)
        if not rows:
            continue
        if out.count(above) != 1:
            raise Clash("the row above a new row changed")
        at = out.index(above) + 1
        while at < len(out) and out[at].startswith("|") and out[at] not in known:
            at += 1
        have = {key(r) for r in out if r.startswith("|")}
        new = [r for r in rows if r not in out]
        same = [key(r) for r in new if key(r) in have]
        if same:
            raise Clash(f"both add a row for {same[0][:60]}")
        out[at:at] = new
    return "\n".join(out)


def _line(row: dict[str, str]) -> str:
    buf = io.StringIO()
    csv.writer(buf, lineterminator="").writerow([row.get(c) or "" for c in dq.COLS])
    return buf.getvalue()


def lint(text: str, open_ids: set[str]) -> list[str]:
    split(text)
    items = [dq.Item(item=r["ITEM"], title=r["TITLE"], kind=r["KIND"], lane=r["LANE"],
                     priority=r["PRIORITY"], size=r["SIZE"], deadline=r["DEADLINE"],
                     status=r["STATUS"], owner=r["OWNER"], depends=r["DEPENDS"].split(),
                     needs_ruling=r["NEEDS_RULING"], raised=r["RAISED"], source=r["SOURCE"],
                     note=r["NOTE"] or "", site_impact=r["SITE_IMPACT"] or "",
                     extra_fields=len(r.get(None) or []))
             for r in csv.DictReader(io.StringIO(text), restval="")]
    return dq.lint(items, open_ids)


def apply_body(text: str, body: str, pr: int, today: str, already: set[str],
               open_ids: set[str]) -> tuple[str, list[str]]:
    """The file with the rows PR #pr asks for, and one line per change made.

    already: items the pull request edited in the file itself; its own edit wins
    over the "Item:" line.
    """
    head, rows = split(text)
    if head.split(",") != dq.COLS:
        raise Clash("the columns of DEV_QUEUE.csv are not the ones dev_queue.py knows")
    parsed = lambda item: dict(zip(dq.COLS, next(csv.reader([rows[item]])) + [""] * len(dq.COLS)))
    asked: list[dict[str, str]] = []
    for m in BLOCK.finditer(body or ""):
        reader = csv.DictReader(io.StringIO(m.group(1)), restval="", strict=True)
        unknown = [c for c in reader.fieldnames or [] if c not in dq.COLS]
        if unknown or "ITEM" not in (reader.fieldnames or []):
            raise Clash(f"its dev-queue block has columns the queue does not have ({', '.join(unknown)})"
                        if unknown else "its dev-queue block has no ITEM column")
        for r in reader:
            if None in r:
                raise Clash("a row in its dev-queue block has too many cells: quote text that holds a comma")
            asked.append({k: v.strip() for k, v in r.items()})

    last = max((int(i[3:]) for i in rows if dq.ITEM_ID.match(i)), default=0)
    number: dict[str, str] = {}
    for r in asked:
        if NEW.match(r["ITEM"]):
            if r["ITEM"] in number:
                raise Clash(f"{r['ITEM']} is in its dev-queue block twice: use NEW-1, NEW-2")
            last += 1
            number[r["ITEM"]] = f"DQ-{last:04d}"
    done: list[str] = []
    status_given: set[str] = set()
    for r in asked:
        item = number.get(r["ITEM"], r["ITEM"])
        if r.get("DEPENDS"):
            r["DEPENDS"] = " ".join(number.get(d, d) for d in r["DEPENDS"].split())
        if r["ITEM"] in number:
            row = {"STATUS": "open", "RAISED": today, "SOURCE": f"PR {pr}"}
            row.update({k: v for k, v in r.items() if v})
            row["ITEM"] = item
            done.append(f"{item} added: {row.get('TITLE', '')}")
        elif item in rows:
            row = parsed(item)
            row.update({k: v for k, v in r.items() if v})
            done.append(f"{item} updated")
        else:
            raise Clash(f"its dev-queue block names {item}, which is not in the queue")
        if r.get("STATUS"):
            status_given.add(item)
        rows[item] = _line(row)
    for item in dq.declared_items(body):
        if item in already or item in status_given or item not in rows:
            continue
        row = parsed(item)
        if row["STATUS"] in dq.GONE:
            continue
        row["STATUS"] = "done"
        row["NOTE"] = (row["NOTE"] + "; " if row["NOTE"] else "") + f"PR {pr} merged {today} PT"
        rows[item] = _line(row)
        done.append(f"{item} done")
    out = "\n".join([head, *rows.values()]) + "\n"
    before = set(lint(text, open_ids))
    errs = [e for e in lint(out, open_ids) if e not in before]
    if errs:
        raise Clash("its queue rows do not pass the queue check: " + "; ".join(errs))
    return out, done
