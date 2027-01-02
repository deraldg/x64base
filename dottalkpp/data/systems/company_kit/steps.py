"""Read a company's year and write steps to it, in x64base or in a SQLite copy, the same way for both.

A step is a list of (statement, how many rows it must change). All of it is written or none of it. The engine refuses to
commit after a failed statement, but a statement that matches no row is not a failure to it, and here it is.
"""
from __future__ import annotations

import datetime as dt
import re
import sqlite3
import subprocess
import tempfile
import threading
from pathlib import Path


class Refused(Exception):
    """A step that must not be done now, and why. Nothing was written."""


def talk(engine, text, mark):
    """Sends text to an open dottalkpp and gives its lines until one ends with mark, or until it stops. It sends and reads at the same time: a pipe holds only 4 KB on Windows,
    and when the answers to a long step filled it, each would wait for the other for ever."""
    def send():
        try:
            engine.stdin.write(text)
            engine.stdin.flush()
        except (OSError, ValueError):                       # it stopped: the reader sees that, with its last words
            pass

    sender = threading.Thread(target=send, daemon=True)
    sender.start()
    for line in engine.stdout:
        line = line.rstrip("\r\n")
        yield line
        if line.endswith(mark):
            break
    sender.join(20)


class Sqlite:
    """A SQLite copy of the year. Used by the test, and by anyone without the engine."""

    def __init__(self, path):
        self.conn = sqlite3.connect(path, isolation_level=None)

    def ask(self, sql):
        return [list(row) for row in self.conn.execute(sql)]

    def write(self, statements):
        self.conn.execute("BEGIN IMMEDIATE")
        try:
            for sql, rows in statements:
                if (n := self.conn.execute(sql).rowcount) != rows:
                    raise RuntimeError(f"{n} rows instead of {rows}: {sql}")
        except BaseException:
            self.conn.execute("ROLLBACK")
            raise
        self.conn.execute("COMMIT")

    def close(self):
        """Windows does not delete a file that is still open."""
        self.conn.close()


class EngineCopy:
    """A copy of the year in x64base tables, through the dottalkpp program. home holds its dbf, indexes and lmdb folders and is
    somewhere under data, the engine's own data folder. A company makes a class of its own from this one and gives it:"""
    tables = ()             # the names of its tables
    how_to_copy = ""        # the command that makes the copy

    def __init__(self, program, home, data):
        self.program, self.home, self.data = Path(program).resolve(), Path(home).resolve(), Path(data).resolve()
        if not self.program.is_file():
            raise SystemExit(f"No program at {program}. Build dottalkpp, or name one with --engine.")
        if not (self.home / "dbf").is_dir():
            raise SystemExit(f"There is no working copy yet. Make one with: {self.how_to_copy}")

    def run(self, lines, tables):
        rel = self.home.relative_to(self.data).as_posix()
        script = [f"SET PATH {slot} {rel}/{slot.lower()}" for slot in ("DBF", "INDEXES", "LMDB")]
        for area, table in enumerate(tables, 1):
            script += [f"SELECT {area}", f"USE {table}"]
        script += ["SET MODE SQL", *lines]
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "step.dts"
            path.write_text("\n".join(script) + "\n", encoding="utf-8")
            done = subprocess.run([str(self.program), "--script", str(path)], cwd=self.data, stdin=subprocess.DEVNULL,
                                  capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
        return done.stdout.splitlines()

    @classmethod
    def tables_in(cls, sql):
        return [t for t in dict.fromkeys(re.findall(r"\b(?:FROM|JOIN|INTO|UPDATE)\s+(\w+)", sql)) if t in cls.tables]

    def ask(self, sql, after=()):
        """after: statements to answer as if they were done. They are rolled back, so nothing is written."""
        out = self.run([*(["BEGIN", *after] if after else []), "ECHO ==ask==", sql, "ECHO ==end==", *(["ROLLBACK"] if after else [])],
                       list(dict.fromkeys(t for q in (sql, *after) for t in self.tables_in(q))))
        try:
            start = next(i for i, line in enumerate(out) if line.endswith("==ask=="))
            body = out[start + 1:next(i for i, line in enumerate(out) if line.endswith("==end=="))]
            end = next(i for i, line in enumerate(body) if re.search(r"\d+ row\(s\) selected", line))
        except StopIteration:
            raise RuntimeError("the engine gave no answer to: " + sql + "\n" + "\n".join(out[-8:])) from None
        body = [re.sub(r"^sql> ", "", line) for line in body[:end]]
        rows = [line for line in body if line.strip() and not line.startswith(("SQLSEL:", "[INDEX TRACE]"))]
        return [[None if v.strip() == ".NULL." else v.strip() for v in line.split(" | ")] for line in rows[1:]]

    def write(self, statements):
        self._transaction(statements, "ROLLBACK")       # the rehearsal
        self._transaction(statements, "COMMIT")

    def _transaction(self, statements, ending):
        lines = ["BEGIN"]
        for i, (sql, _rows) in enumerate(statements):
            lines += [f"ECHO =={i}==", sql]
        out = self.run([*lines, f"ECHO =={len(statements)}==", ending, "ECHO ==end=="],
                       list(dict.fromkeys(t for sql, _rows in statements for t in self.tables_in(sql))))
        text = "\n".join(out)
        for i, (sql, rows) in enumerate(statements):
            part = text.partition(f"=={i}==")[2].partition(f"=={i + 1}==")[0]
            staged = re.search(r"staged (\d+) row\(s\) in the active transaction", part)
            if not staged or int(staged[1]) != rows:
                raise RuntimeError(("the rehearsal failed, so nothing was written" if ending == "ROLLBACK" else
                                    "THE WRITE DID NOT GO AS REHEARSED. Look at the data before going on") +
                                   f":\n{sql}\n{part.strip()}")
        last = text.partition(f"=={len(statements)}==")[2]
        if ending == "COMMIT" and "transaction committed" not in last:
            raise RuntimeError(f"the engine did not confirm the write:\n{last.strip()}")


class EngineNow:
    """The moment a row is written, in UTC, by x64base's own clock. For a T field."""
    def __str__(self):
        return "UNOW()"


NOW = EngineNow()


def literal(v):
    if v is None:
        return "NULL"
    if v is NOW:
        return str(v)
    return repr(v) if isinstance(v, (int, float)) else "'" + str(v).replace("'", "''") + "'"


def as_day(text):
    return dt.date.fromisoformat(text if "-" in text else f"{text[:4]}-{text[4:6]}-{text[6:8]}")
