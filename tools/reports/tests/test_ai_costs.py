"""The AI cost log refuses what it says it refuses, and its page stays private. No engine is needed.

Every plan, price and reading here is made up.
Run: python3 tools/reports/tests/test_ai_costs.py
"""
import contextlib
import importlib.util
import io
import struct
import subprocess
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
ac = gw.ai_costs


def write_x64(path: Path, fields: list, rows: list[dict]) -> None:
    """The part of an x64 table that the page's reader uses: descriptors at byte 96, then records."""
    decimals = {"N": 2}
    head, at = b"", 1
    for name, typ, width in fields:
        width = width or 8
        head += struct.pack("<11scIBB14x", name.encode(), typ.encode(), at, width, decimals.get(typ, 0))
        at += width
    head = bytes(96) + head + b"\r"
    head = head[:4] + struct.pack("<IHH", len(rows), len(head), at) + head[12:]
    body = b"".join(b" " + b"".join((r[n].rjust(w) if t == "N" else r[n].ljust(w or 8)).encode()
                                   for n, t, w in fields) for r in rows)
    path.write_bytes(head + body)


class CostLog(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def run_tool(self, *args: str) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = ac.main(["--root", str(self.root), *args])
        return rc, out.getvalue()

    def add(self, **change) -> tuple[int, str]:
        opts = {"ai": "alpha", "item": "whole account", "amount": "12.5", "unit": "pct_used",
                "period": "week", "date": "20260102", **change}
        return self.run_tool("add", "--no-rebuild", *(x for k, v in opts.items() for x in (f"--{k}", v)))

    def rows(self, table: str) -> list[dict]:
        return ac.LEDGER.read(self.root, f"{table}_LOG_v1.csv")

    def build_tables(self) -> None:
        for table in (ac.PLAN, ac.COST):
            write_x64(self.root / ac.qc.REPORTS_REL / f"{table}.dbf", ac.LAYOUT[table], self.rows(table))

    def test_readings_get_ids_by_day(self) -> None:
        for change in ({}, {"date": "20260103"}, {}):
            self.assertEqual(self.add(**change)[0], 0)
        self.assertEqual([r["READ_ID"] for r in self.rows(ac.COST)],
                         ["ai.20260102.001", "ai.20260103.001", "ai.20260102.002"])
        self.assertEqual(self.rows(ac.COST)[0]["AMOUNT"], "12.50")

    def test_bad_values_are_refused_and_not_logged(self) -> None:
        for change, why in (({"item": "x" * 49}, "the field holds 48"), ({"note": "a | b"}, "without '|'"),
                            ({"date": "20261340"}, "is not YYYYMMDD"), ({"amount": "1.234"}, "two decimals"),
                            ({"amount": "about 3"}, "two decimals"), ({"ai": "Alpha"}, "lower-case"),
                            ({"time": "25:00"}, "is not HH:MM"), ({"resets": "Thursday"}, "RESETS")):
            rc, out = self.add(**change)
            self.assertEqual(rc, 1, change)
            self.assertIn(why, out)
        self.assertEqual(self.rows(ac.COST), [])

    def test_the_document_names_every_field(self) -> None:
        doc = (ROOT / "docs" / "datadict" / "AI_COST_LOG_V1.md").read_text(encoding="utf-8")
        for fields in ac.LAYOUT.values():
            for name, typ, _ in fields:
                self.assertIn(f"| {name} | {typ} | ", doc)
        for unit in ac.UNITS:
            self.assertIn(f"`{unit}`", doc)

    def test_the_log_is_not_in_git(self) -> None:
        for table in (ac.PLAN, ac.COST):
            for name in (f"{table}_LOG_v1.csv", f"{table}.dbf"):
                path = (ac.qc.REPORTS_REL / name).as_posix()
                self.assertEqual(subprocess.run(["git", "check-ignore", "-q", path], cwd=ROOT).returncode, 0, path)

    def test_page(self) -> None:
        self.assertIn("No readings yet", ac.render(self.root))
        self.add(amount="80")
        self.add(amount="12.5", date="20260105")
        self.add(item="a <b> routine", amount="620000", unit="tokens_in", period="run")
        self.run_tool("plan", "--no-rebuild", "--ai", "alpha", "--name", "Old", "--usd", "99", "--date", "20260101")
        self.run_tool("plan", "--no-rebuild", "--ai", "alpha", "--name", "New", "--usd", "10", "--renews", "20270101", "--access", "reads <mail>", "--date", "20260102")
        self.run_tool("plan", "--no-rebuild", "--ai", "beta", "--name", "not known yet")
        self.build_tables()
        page = ac.render(self.root)
        self.assertIn("<b>$10.00 a month</b>, known prices only", page)
        self.assertIn("price not known for 1", page)
        self.assertIn('style="width:12.5%"', page)
        self.assertNotIn('style="width:80%"', page)
        self.assertIn("a &lt;b&gt; routine", page)
        self.assertIn("<td>2027-01-01</td><td>reads &lt;mail&gt;</td>", page)
        self.assertIn("620,000 input tokens", page)
        self.assertNotIn("ai_costs.py rebuild</code>", page)
        self.add()
        self.assertIn("SYSAICOST has 3 rows and its log has 4", ac.render(self.root))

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

        for path in ("/AI/costs", "/AI/costs/", "/reports/costs"):
            status, body = get(path, "localhost:3000")
            self.assertEqual(status, 200)
            self.assertIn("<h1>AI costs</h1>", body)
        self.assertEqual(get("/AI/costs", "grimwood:3000")[0], 404)


if __name__ == "__main__":
    unittest.main()
