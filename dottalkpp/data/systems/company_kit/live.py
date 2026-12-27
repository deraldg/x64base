"""A company's screens, read from its x64base tables while you look. A small web server on this computer, for this computer only.

It watches the tables of the company's app. When a step was written, it asks them again, all of the page's questions through one dottalkpp program,
and every open page takes the new answers. It only reads: there is no address that changes anything, and pay is refused by name (screens.py).
SQLite is not underneath and not beside it: the app's copy has no SQLite file, so nothing referees these answers. The company's live test does that.

A read is thrown away and done again when the tables changed while it was made, so a page never shows half a step.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import sys
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from . import Problem
from .app_desk import AppEngine
from .app_maker import PRIVATE
from .screens import DATA, STAGED, X64base
from .steps import Refused

KINDS = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8", ".ttf": "font/ttf", ".woff2": "font/woff2"}


class AppTables(X64base):
    """The tables in the app's own copy, through one program that is closed after the read."""

    def __init__(self, program, home, T):
        self.T, self.tables, self.used, self.count = T, list(T), set(), 0
        self.engine = AppEngine(T, DATA, program, home / "dbf", home, only_try=True)

    def run(self, lines, tables):
        return self.engine.run(lines, tables)

    def close(self):
        self.engine.close()


class Watch:
    """The newest answers, as the text of data.js. read: from a source to that text."""

    def __init__(self, program, home, T, read):
        self.program, self.home, self.T, self.read = Path(program), Path(home).resolve(), T, read
        self.text, self.version, self.wrong, self.seen = "", 0, "", None
        self.started = int(time.time())
        self.files = [self.home / "dbf" / f"{t}.dbf" for t in T if t not in PRIVATE]

    def tables_now(self):
        """What changes when a step is written. None while one is being written, or when the app is getting a new copy."""
        if (self.home / "work" / "busy").exists():
            return None
        try:
            return tuple((s.st_mtime_ns, s.st_size) for s in map(os.stat, self.files))
        except OSError:
            return None

    def look(self):
        """Read again if the tables changed. True when there is something new."""
        before = self.tables_now()
        if before is None or before == self.seen:
            return False
        try:
            source = AppTables(self.program, self.home, self.T)
            try:
                text = self.read(source)
            finally:
                source.close()
        except (Problem, Refused, RuntimeError, OSError, ValueError, LookupError) as e:
            if self.tables_now() == before:     # it is not a step that came in between
                self.wrong, self.seen = str(e), before
            return False
        if self.tables_now() != before:
            return False
        live = dict(version=self.name(self.version + 1), at=dt.datetime.now().strftime("%H:%M:%S"))
        self.text, self.wrong, self.seen = f"{text}window.LIVE = {json.dumps(live)};\n", "", before
        self.version += 1       # last: whoever sees the new number gets the new text
        return True

    def name(self, version):
        return f"{self.started}-{version}"

    def now(self):
        return dict(version=self.name(self.version), wrong=self.wrong)

    def keep_looking(self, every=1.0):
        while True:
            time.sleep(every)
            if self.look():
                print(f"{dt.datetime.now():%H:%M:%S} the tables changed, and the page has the new answers", flush=True)


def server(watch, folder, port):
    """The screens in folder, with the answers of watch. The page's fonts are in the catalog beside it."""
    files = {f"/{folder.name}/{p.name}": p for p in folder.iterdir() if p.suffix in KINDS and p.name != "data.js"}
    files |= {f"/catalog/fonts/{p.name}": p for p in (folder.parent / "catalog" / "fonts").glob("*") if p.suffix in KINDS}
    files[f"/{folder.name}/"] = folder / "index.html"

    class Page(BaseHTTPRequestHandler):
        def do_GET(self):
            # only this computer's own names: a page elsewhere could otherwise point its name here and read along
            if self.headers.get("Host", "") not in (f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}"):
                return self.answer(403, "text/plain", b"This page is for this computer only.")
            path = self.path.partition("?")[0]
            if path == "/":
                return self.answer(302, "text/plain", b"", Location=f"/{folder.name}/")
            if path == "/now":
                return self.answer(200, "application/json", json.dumps(watch.now()).encode())
            if path == f"/{folder.name}/data.js":
                return self.answer(200, KINDS[".js"], watch.text.encode())
            if path in files:
                return self.answer(200, KINDS[files[path].suffix], files[path].read_bytes())
            return self.answer(404, "text/plain", b"There is nothing here.")

        def answer(self, code, kind, body, **more):
            self.send_response(code)
            for k, v in {"Content-Type": kind, "Content-Length": len(body), "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff", **more}.items():
                self.send_header(k, str(v))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    class Server(ThreadingHTTPServer):
        daemon_threads = True
        allow_reuse_address = os.name != "nt"       # on Windows it would let two programs share one port
    return Server(("127.0.0.1", port), Page)


def main(about, app, T, folder, read, port, start_app):
    """The command. app: the app's folder. start_app: how to make its data copy."""
    ap = argparse.ArgumentParser(description=about, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", type=Path, default=app / "data", help="the app's data copy")
    ap.add_argument("--engine", type=Path, default=STAGED)
    ap.add_argument("--port", type=int, default=port)
    ap.add_argument("--no-browser", action="store_true")
    a = ap.parse_args()
    if not (a.data / "dbf").is_dir():
        print(f"STOP: the app has no tables yet in {a.data}. Start it once: {start_app}")
        return 1
    if not a.engine.is_file():
        print(f"STOP: there is no program at {a.engine}. On Windows datarun.ps1 puts it there; or name one with --engine")
        return 1
    try:
        page = server(watch := Watch(a.engine, a.data, T, read), folder, a.port)
    except OSError as e:
        print(f"STOP: port {a.port} can't be used ({e.strerror}). Is the page open already? Another one: --port {a.port + 1}")
        return 1
    print("Reading the tables", flush=True)
    for _ in range(20):         # a step may be on its way in
        if watch.look() or watch.wrong:
            break
        time.sleep(1)
    if not watch.text:
        print("STOP:", watch.wrong or "the tables could not be read: the app is busy with a step, or some are missing")
        return 1
    url = f"http://127.0.0.1:{page.server_port}/"
    print(f"{url}  Only this computer can open it. Ctrl+C stops it.", flush=True)
    threading.Thread(target=watch.keep_looking, daemon=True).start()
    if not a.no_browser:
        webbrowser.open(url)
    try:
        page.serve_forever()
    except KeyboardInterrupt:
        print("Stopped")
    finally:
        page.server_close()
    return 0


if __name__ == "__main__":
    sys.exit("A company starts this with its own facts, such as long_tom_creamery/scripts/ltc_live.py")
