"""The coordination page shows each queue from its own file, survives a missing one, and stays private.

No engine is needed. Run: python3 tools/reports/tests/test_coordination_view.py
"""
import datetime as dt
import importlib.util
import struct
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("gateway", ROOT / "tools" / "reports" / "serve_dynamic_reports.py")
gw = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gw)
cv = gw.coordination_view
dq = cv._load("dev_queue", "tools/git/dev_queue.py")
rp = cv._load("run_passes", "tools/passes/run_passes.py")

NOW = dt.datetime(2026, 1, 10, 12, tzinfo=dt.timezone.utc)


def slot(when: dt.datetime) -> bytes:
    ms = (when.hour * 3600 + when.minute * 60 + when.second) * 1000
    return struct.pack("<iI", when.toordinal() + 1721425, ms)


def write_x64(path: Path, rows: list[dict]) -> None:
    """The part of an x64 table the reader uses. A bytes value is a binary slot, text is a C field."""
    path.parent.mkdir(parents=True, exist_ok=True)
    head, at, widths = b"", 1, {}
    for name, first in rows[0].items():
        widths[name] = 8 if isinstance(first, bytes) else max(len(r[name]) for r in rows) or 1
        head += struct.pack("<11scII12x", name.encode(), b"T" if isinstance(first, bytes) else b"C", at, widths[name])
        at += widths[name]
    head = bytes(96) + head + b"\r"
    head = head[:4] + struct.pack("<IHH", len(rows), len(head), at) + head[12:]
    path.write_bytes(head + b"".join(
        b" " + b"".join(v if isinstance(v, bytes) else v.ljust(widths[n]).encode() for n, v in r.items()) for r in rows))


def write_dtx(path: Path, texts: list[str]) -> None:
    reader = cv._load("dtxread", "tools/memo/dtxread.py")
    out = struct.pack(reader.HDR, b"DTX1", 1, 0, 4096, 16, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 0, 0, b"")
    for n, text in enumerate(texts, 1):
        body = text.encode()
        out += struct.pack(reader.OBJ, b"OBJ1", 1, 1, n, len(body), len(body), 0, 0, 0, 0) + body
        out += bytes(-len(out) % 16)
    path.write_bytes(out)


class CoordinationPage(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.passes = self.root / "dottalkpp" / "data" / "passes"
        (self.root / "coordination").mkdir()

    def queue(self, *rows: dict) -> None:
        lines = [",".join(dq.COLS)] + [",".join(r.get(c, "") for c in dq.COLS) for r in rows]
        (self.root / "coordination" / "DEV_QUEUE.csv").write_text("\n".join(lines) + "\n", encoding="ascii")
        (self.root / "coordination" / "OPEN_ITEMS.md").write_text("", encoding="ascii")

    def check_run(self, verdict: str, when: dt.datetime) -> dict:
        return {"RUN_ID": "x", "PASS_ID": "PASS.OPENITEMS", "STARTED": slot(when), "ENDED": slot(when),
                "VERDICT": verdict, "SUMMARY": bytes(8)}

    def catalog(self) -> None:
        (self.root / "tools" / "passes").mkdir(parents=True)
        (self.root / "tools" / "passes" / "passes.csv").write_bytes((ROOT / "tools" / "passes" / "passes.csv").read_bytes())

    def test_rulings_come_first_and_text_is_escaped(self) -> None:
        base = {"KIND": "fix", "PRIORITY": "P2", "SIZE": "S", "STATUS": "open", "RAISED": "2026-01-01"}
        self.queue({**base, "ITEM": "DQ-0001", "TITLE": "ready <b>item</b>", "LANE": "AIF-001"},
                   {**base, "ITEM": "DQ-0002", "TITLE": "asks", "NEEDS_RULING": "pick & choose"})
        line, page = cv.rulings_and_queue(self.root, NOW)
        self.assertIn("1 item waiting for a ruling", line)
        self.assertIn("0 in progress, 1 ready to start", line)
        self.assertIn("ready &lt;b&gt;item&lt;/b&gt;", page)
        self.assertLess(page.index("pick &amp; choose"), page.index("Dev queue"))

    def test_pull_requests_are_the_newest_pr_run_only(self) -> None:
        folder = self.root / "dottalkpp" / "data" / "metadata" / "reports"
        run = {"RUN_ID": "prq.1", "QUEUE": "pr", "RUN_TS": "2026-01-09T07:15:00-08:00", "REPO": "o/r"}
        write_x64(folder / "SYSQRUN.dbf", [run, {**run, "RUN_ID": "prq.2"}, {**run, "RUN_ID": "zzz", "QUEUE": "dev"}])
        item = {"RUN_ID": "prq.1", "POS": "1", "ITEM": "#7", "STATE": "READY", "TITLE": "old", "WHY": ""}
        write_x64(folder / "SYSQITEM.dbf", [item, {**item, "RUN_ID": "prq.2", "ITEM": "#8", "TITLE": "new"}])
        line, page = cv.pull_requests(self.root, NOW)
        self.assertIn("1 pull request open", line)
        self.assertIn('<a href="https://github.com/o/r/pull/8">#8</a>', page)
        self.assertNotIn("old", page)

    def test_checks_use_the_newest_run_and_say_when_results_were_not_saved(self) -> None:
        self.catalog()
        write_x64(self.passes / "SYSPASSRUN.dbf", [self.check_run("FAIL", NOW), self.check_run("OK", NOW - dt.timedelta(days=1))])
        find = {"FIND_KEY": "k1", "PASS_ID": "PASS.OPENITEMS", "SEVERITY": "FAIL", "STATE": "open",
                "FIRST_SEEN": slot(NOW), "LAST_SEEN": slot(NOW), "TEXT": struct.pack("<Q", 2)}
        write_x64(self.passes / "SYSPASSFIND.dbf", [find, {**find, "STATE": "closed", "TEXT": struct.pack("<Q", 1)},
                                                    {**find, "STATE": "oi-due", "SEVERITY": "REVIEW"}])
        write_dtx(self.passes / "SYSPASSFIND.dtx", ["gone text", "the <open> text"])
        line, page = cv.checks(self.root, NOW)
        self.assertIn("1 check failing, 0 to look at", line)
        self.assertNotIn("did not save", line)
        self.assertIn("the &lt;open&gt; text", page)
        self.assertNotIn("gone text", page)
        self.assertIn("1 older finding not listed", page)
        (self.passes / "logs").mkdir()
        (self.passes / "logs" / "run_20260110.log").write_text("ok\npasses: ERROR -- engine refused an IMPORT\n")
        line, page = cv.checks(self.root, NOW)
        self.assertIn("the newest daily run did not save its results", line)
        self.assertIn("engine refused an IMPORT", page)

    def test_x64_time_keeps_bytes_that_look_like_spaces(self) -> None:
        when = dt.datetime(2026, 12, 26, 19, 38, 32, tzinfo=dt.timezone.utc)
        self.assertEqual(cv.x64_time(slot(when)), when)
        self.assertIsNone(cv.x64_time(bytes(8)))

    def test_a_missing_source_costs_its_own_section_only(self) -> None:
        self.queue()
        page = cv.render(self.root, NOW)
        self.assertIn("Pull requests: not available", page)
        self.assertIn("Hand-offs: not available", page)
        self.assertIn("Nothing is waiting for a ruling.", page)

    def test_only_this_computer_can_open_it(self) -> None:
        server = gw.DynamicReportServer(("127.0.0.1", 0), gw.Handler, repo_root=self.root,
                                        upstream="http://127.0.0.1:9", write_enabled=False)
        self.addCleanup(server.server_close)

        def get(path: str, host: str):
            threading.Thread(target=server.handle_request, daemon=True).start()
            req = urllib.request.Request(f"http://127.0.0.1:{server.server_address[1]}{path}", headers={"Host": host})
            with mock.patch.object(gw.Handler, "log_message"):
                try:
                    with urllib.request.urlopen(req, timeout=10) as r:
                        return r.status, r.read().decode()
                except urllib.error.HTTPError as exc:
                    return exc.code, ""

        for path in ("/AI/coordination", "/AI/coordination/", "/reports/coordination"):
            status, body = get(path, "localhost:3000")
            self.assertEqual(status, 200)
            self.assertIn("<h1>Coordination</h1>", body)
        self.assertEqual(get("/AI/coordination", "grimwood:3000")[0], 404)


if __name__ == "__main__":
    unittest.main()
