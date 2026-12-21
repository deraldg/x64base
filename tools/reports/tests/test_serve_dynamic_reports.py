import http.server
import importlib.util
import io
import socket
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from unittest import mock


MODULE_PATH = Path(__file__).resolve().parents[1] / "serve_dynamic_reports.py"
SPEC = importlib.util.spec_from_file_location("serve_dynamic_reports", MODULE_PATH)
MODULE = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(MODULE)


def _server(**kwargs):
    # The builder runs with cwd=repo_root, so it must be a real directory.
    return MODULE.DynamicReportServer(
        ("127.0.0.1", 0),
        MODULE.Handler,
        repo_root=Path(tempfile.gettempdir()),
        upstream="http://127.0.0.1:3002",
        write_enabled=False,
        **kwargs,
    )


def _fake_builder(*, exit_code=0, sleep=0):
    """A stand-in for build_reports.py that finishes in well under a second."""
    script = (
        "import sys, time, pathlib\n"
        f"time.sleep({sleep})\n"
        "out = pathlib.Path(sys.argv[sys.argv.index('--out') + 1])\n"
        "(out / 'index.html').write_text("
        "'<html><body><div class=\"wrap\"><h1>FAKE INDEX</h1></div></body></html>')\n"
        f"sys.exit({exit_code})\n"
    )
    return lambda _root, out: [sys.executable, "-c", script, "--out", str(out)]


def _get(server, path):
    worker = threading.Thread(target=server.handle_request, daemon=True)
    worker.start()
    url = f"http://127.0.0.1:{server.server_address[1]}{path}"
    began = time.monotonic()
    try:
        with mock.patch.object(MODULE.Handler, "log_message"):
            try:
                with urllib.request.urlopen(url, timeout=10) as response:
                    return response.status, response.headers, response.read(), \
                        time.monotonic() - began
            except urllib.error.HTTPError as exc:
                return exc.code, exc.headers, exc.read(), time.monotonic() - began
    finally:
        worker.join(timeout=5)


class ReportRouteTests(unittest.TestCase):
    def test_report_routes_keep_existing_urls(self):
        cases = {
            "/AI": "index.html",
            "/AI/": "index.html",
            "/AI/AI_PORTAL_REPORT.html": "AI_PORTAL_REPORT.html",
            "/reports": "index.html",
            "/reports/": "index.html",
            "/reports/index.html?v=local-preview": "index.html",
            "/reports/AI_PORTAL_REPORT.html": "AI_PORTAL_REPORT.html",
            "/reports/AI_PORTAL_REPORT/": "AI_PORTAL_REPORT.html",
            "/reports/BBS_BOARDS_REPORT.html": "BBS_BOARDS_REPORT.html",
            "/reports/BBS_ACCESS_REPORT/": "BBS_ACCESS_REPORT.html",
            "/reports/AIF_RULINGS_REPORT.html": "AIF_RULINGS_REPORT.html",
            "/AI/OPEN_ITEMS_REPORT.html": "OPEN_ITEMS_REPORT.html",
            "/AI/open-items": "OPEN_ITEMS_REPORT.html",
            "/AI/contracts": "CONTRACT_INVENTORY_REPORT.html",
        }
        for path, expected in cases.items():
            with self.subTest(path=path):
                self.assertEqual(MODULE.report_name_for_path(path), expected)

    def test_non_report_and_unknown_report_routes_are_not_aliases(self):
        self.assertIsNone(MODULE.report_name_for_path("/products/labtalk/"))
        self.assertIsNone(MODULE.report_name_for_path("/reports/not-a-report.html"))
        self.assertIsNone(MODULE.report_name_for_path("/AI/console"))

    def test_live_response_is_visibly_labeled(self):
        original = (
            b'<html><body><div class="wrap" data-pagefind-body>'
            b'<h1>Report</h1></div></body></html>'
        )
        rendered = MODULE.decorate_live_html(original, "2026-08-03T23:00:00Z")
        text = rendered.decode("utf-8")
        self.assertIn("LIVE LOCAL VIEW", text)
        self.assertIn("2026-08-03T23:00:00Z", text)
        self.assertIn("Reload to re-read", text)

    def test_live_builder_uses_authoritative_fragments(self):
        repo = Path("repo-root")
        out = Path("temporary-output")
        command = MODULE.report_builder_command(repo, out)
        source = command.index("--source")
        self.assertEqual(command[source + 1], "fragments")
        self.assertNotIn("--public", command)

    def test_development_startup_requires_explicit_write_opt_in(self):
        startup = (MODULE_PATH.parents[2] / "start-ai.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$EnableWrite", startup)
        self.assertIn("if ($EnableWrite)", startup)
        self.assertNotIn("Stop-Process", startup)
        self.assertIn("refusing to stop an unverified process", startup)
        self.assertIn("/AI/health", startup)
        self.assertIn("READY will not be announced", startup)
        gateway_line = next(
            line for line in startup.splitlines() if line.lstrip().startswith("$gwArgs =")
        )
        self.assertIn("{2}", gateway_line)
        self.assertNotIn("--enable-write", gateway_line)

    def test_health_payload_names_live_and_snapshot_sources(self):
        class Response:
            status = 200

            def __enter__(self):
                return self

            def __exit__(self, *_args):
                return False

        server = MODULE.DynamicReportServer(
            ("127.0.0.1", 0),
            MODULE.Handler,
            repo_root=Path("repo-root"),
            upstream="http://127.0.0.1:3002",
            write_enabled=False,
        )
        server.last_render_at = "2026-08-16T00:00:00Z"
        try:
            with mock.patch.object(MODULE.urllib.request, "urlopen", return_value=Response()), \
                 mock.patch.object(
                     MODULE.maint_server,
                     "_registry_health",
                     return_value={"ok": True, "items": [], "pending_total": 0},
                 ):
                payload = server.health_payload()
        finally:
            server.server_close()
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["mode"], "live-development")
        self.assertEqual(payload["report_source"], "authoritative registry fragments")
        self.assertEqual(payload["snapshot_source"], "reviewed flat registries")
        self.assertFalse(payload["execute_enabled"])

    def test_unhealthy_payload_uses_service_unavailable(self):
        self.assertEqual(MODULE.health_status_code({"ok": True}), 200)
        self.assertEqual(MODULE.health_status_code({"ok": False}), 503)

    def test_health_route_returns_503_when_upstream_is_down(self):
        server = MODULE.DynamicReportServer(
            ("127.0.0.1", 0),
            MODULE.Handler,
            repo_root=Path("repo-root"),
            upstream="http://127.0.0.1:1",
            write_enabled=False,
        )
        server.last_render_at = "2026-08-16T00:00:00Z"
        worker = threading.Thread(target=server.handle_request, daemon=True)
        try:
            with mock.patch.object(MODULE.Handler, "log_message"), \
                 mock.patch.object(
                     MODULE.maint_server,
                     "_registry_health",
                     return_value={"ok": True, "items": [], "pending_total": 0},
                 ):
                worker.start()
                url = f"http://127.0.0.1:{server.server_address[1]}/AI/health"
                with self.assertRaises(MODULE.urllib.error.HTTPError) as failed:
                    MODULE.urllib.request.urlopen(url, timeout=5)
                self.assertEqual(failed.exception.code, 503)
                self.assertIn(b'"ok": false', failed.exception.read())
        finally:
            worker.join(timeout=5)
            server.server_close()

    def test_health_never_runs_the_builder(self):
        class Response:
            status = 200

            def __enter__(self):
                return self

            def __exit__(self, *_args):
                return False

        server = _server()
        try:
            with mock.patch.object(server, "build_reports_once") as build, \
                 mock.patch.object(MODULE.subprocess, "run") as run, \
                 mock.patch.object(MODULE.urllib.request, "urlopen", return_value=Response()), \
                 mock.patch.object(
                     MODULE.maint_server,
                     "_registry_health",
                     return_value={"ok": True, "items": [], "pending_total": 0},
                 ):
                payload = server.health_payload()
        finally:
            server.server_close()
        build.assert_not_called()
        run.assert_not_called()
        # A first build still running is not a fault, but it is visible.
        self.assertTrue(payload["ok"])
        self.assertFalse(payload["reports"]["ready"])
        self.assertEqual(payload["reports"]["refresh_seconds"], 300)

    def test_report_before_first_build_answers_503_at_once(self):
        server = _server()
        try:
            with self.assertRaises(MODULE.ReportsNotReady):
                server.render_report("index.html")
            code, headers, body, seconds = _get(server, "/AI/")
        finally:
            server.server_close()
        self.assertEqual(code, 503)
        self.assertEqual(headers.get("Retry-After"), "15")
        self.assertIn(b"Reports are building", body)
        # The browser reloads it by itself; Retry-After alone does not do that.
        self.assertTrue(headers.get("Content-Type", "").startswith("text/html"))
        self.assertIn(b'<meta http-equiv="refresh" content="15">', body)
        self.assertLess(seconds, 5)

    def test_fake_fast_build_is_served_without_rebuilding(self):
        server = _server()
        try:
            with mock.patch.object(MODULE, "report_builder_command", _fake_builder()):
                self.assertTrue(server.build_reports_once())
            self.assertEqual(server.last_render_error, "")
            self.assertTrue(server.last_render_at)
            with mock.patch.object(MODULE.subprocess, "run") as run:
                code, headers, body, _ = _get(server, "/AI/")
                run.assert_not_called()
        finally:
            server.server_close()
        self.assertEqual(code, 200)
        self.assertEqual(headers.get("X-DotTalk-Report-Observed-At"), server.last_render_at)
        self.assertIn(b"FAKE INDEX", body)
        self.assertIn(b"LIVE LOCAL VIEW", body)
        self.assertIn(server.last_render_at.encode(), body)

    def test_failed_build_keeps_last_good_copy(self):
        server = _server()
        try:
            with mock.patch.object(MODULE, "report_builder_command", _fake_builder()):
                self.assertTrue(server.build_reports_once())
            good_at = server.last_render_at
            with mock.patch.object(MODULE, "report_builder_command",
                                   _fake_builder(exit_code=3)):
                self.assertFalse(server.build_reports_once())
            self.assertIn("RuntimeError", server.last_render_error)
            body, observed = server.render_report("index.html")
        finally:
            server.server_close()
        self.assertEqual(observed, good_at)
        self.assertIn(b"FAKE INDEX", body)

    def test_build_timeout_is_recorded_for_health(self):
        server = _server(build_timeout=1)
        try:
            with mock.patch.object(MODULE, "report_builder_command",
                                   _fake_builder(sleep=10)):
                self.assertFalse(server.build_reports_once())
            self.assertIn("TimeoutExpired", server.last_render_error)
            self.assertFalse(server.building)
        finally:
            server.server_close()

    def test_background_builder_populates_reports(self):
        server = _server()
        try:
            with mock.patch.object(MODULE, "report_builder_command", _fake_builder()):
                server.start_background_builder()
                deadline = MODULE.time.monotonic() + 20
                while not server.reports and MODULE.time.monotonic() < deadline:
                    MODULE.time.sleep(0.1)
                server.stop_background_builder()
            self.assertIn("index.html", server.reports)
            self.assertTrue(server.next_build_at or server.building)
        finally:
            server.server_close()

    def test_write_enabled_gateway_rejects_non_loopback_bind(self):
        with mock.patch.object(MODULE.sys, "stderr", io.StringIO()):
            result = MODULE.main(["--bind", "0.0.0.0", "--enable-write"])
        self.assertEqual(result, 2)

    def test_gateway_refuses_a_second_listener_on_the_same_port(self):
        first = MODULE.DynamicReportServer(
            ("127.0.0.1", 0),
            MODULE.Handler,
            repo_root=Path("repo-root"),
            upstream="http://127.0.0.1:3002",
            write_enabled=False,
        )
        try:
            with self.assertRaises(OSError):
                MODULE.DynamicReportServer(
                    first.server_address,
                    MODULE.Handler,
                    repo_root=Path("repo-root"),
                    upstream="http://127.0.0.1:3002",
                    write_enabled=False,
                )
        finally:
            first.server_close()



INVENTORY = "CONTRACT_INVENTORY_REPORT.html"


def _weekly_repo(*copies):
    """A temp repo root holding the scheduled run's dated inventory copies."""
    tmp = tempfile.TemporaryDirectory()
    daily = Path(tmp.name) / "docs" / "reports" / "daily"
    daily.mkdir(parents=True)
    for day in copies:
        (daily / f"CONTRACTS_{day}.html").write_text(
            f'<html><body><div class="wrap"><h1>WEEKLY INVENTORY {day}</h1>'
            "</div></body></html>", encoding="utf-8")
    # Siblings the run also writes; neither is a dated copy of the page.
    (daily / "CONTRACT_INVENTORY_SHARE.html").write_text("<html>share</html>")
    (daily / "contract_inventory_history.jsonl").write_text("")
    return tmp


def _fake_builder_with_inventory():
    """A fake build that (wrongly) emits the inventory too: the gateway must ignore it."""
    script = (
        "import sys, pathlib\n"
        "out = pathlib.Path(sys.argv[sys.argv.index('--out') + 1])\n"
        "(out / 'index.html').write_text('<html><body>FAKE INDEX</body></html>')\n"
        f"(out / '{INVENTORY}').write_text('<html><body>REBUILT INVENTORY</body></html>')\n"
    )
    return lambda _root, out: [sys.executable, "-c", script, "--out", str(out)]


class WeeklyInventoryTests(unittest.TestCase):
    """Owner 2026-12-19: the inventory is weekly, so the live view serves that copy."""

    def _server(self, root):
        return MODULE.DynamicReportServer(
            ("127.0.0.1", 0), MODULE.Handler, repo_root=Path(root),
            upstream="http://127.0.0.1:3002", write_enabled=False)

    def test_background_build_skips_weekly_reports(self):
        command = MODULE.report_builder_command(Path("repo-root"), Path("out"))
        self.assertIn("--skip-weekly", command)

    def test_newest_dated_copy_is_served_with_its_own_date(self):
        with _weekly_repo("2026-12-14", "2026-12-21", "2026-12-07") as root:
            server = self._server(root)
            try:
                with mock.patch.object(MODULE.subprocess, "run") as run:
                    code, headers, body, seconds = _get(server, "/AI/contracts")
                    run.assert_not_called()
            finally:
                server.server_close()
        self.assertEqual(code, 200)  # before any live build: it does not need one
        self.assertIn(b"WEEKLY INVENTORY 2026-12-21", body)
        self.assertIn(b"weekly, built <code>2026-12-21</code>", body)
        self.assertNotIn(b"LIVE LOCAL VIEW", body)
        self.assertEqual(headers.get("X-DotTalk-Report-Mode"), "weekly-copy")
        self.assertEqual(headers.get("X-DotTalk-Report-Observed-At"), "2026-12-21")
        self.assertLess(seconds, 5)

    def test_live_build_output_never_replaces_the_weekly_copy(self):
        with _weekly_repo("2026-12-21") as root:
            server = self._server(root)
            try:
                with mock.patch.object(MODULE, "report_builder_command",
                                       _fake_builder_with_inventory()):
                    self.assertTrue(server.build_reports_once())
                body, observed = server.render_report(INVENTORY)
                index, _ = server.render_report("index.html")
            finally:
                server.server_close()
        self.assertEqual(observed, "2026-12-21")
        self.assertIn(b"WEEKLY INVENTORY 2026-12-21", body)
        self.assertNotIn(b"REBUILT INVENTORY", body)
        self.assertIn(b"FAKE INDEX", index)

    def test_no_copy_yet_is_a_clear_page_not_an_error(self):
        with _weekly_repo() as root:
            server = self._server(root)
            try:
                code, headers, body, _ = _get(server, "/AI/CONTRACT_INVENTORY_REPORT")
            finally:
                server.server_close()
        self.assertEqual(code, 200)
        self.assertTrue(headers.get("Content-Type", "").startswith("text/html"))
        self.assertIn(b"not built yet", body)
        self.assertIn(b"builds it on Mondays", body)
        self.assertNotIn(b"failed", body.lower())

    def test_health_shows_each_weekly_copy_date(self):
        class Response:
            status = 200
            def __enter__(self):
                return self
            def __exit__(self, *_args):
                return False

        def payload(root):
            server = self._server(root)
            try:
                with mock.patch.object(MODULE.urllib.request, "urlopen",
                                       return_value=Response()), \
                     mock.patch.object(MODULE.maint_server, "_registry_health",
                                       return_value={"ok": True, "items": []}):
                    return server.health_payload()
            finally:
                server.server_close()

        with _weekly_repo("2026-12-14", "2026-12-21") as root:
            built = payload(root)
        with _weekly_repo() as root:
            missing = payload(root)
        entry = built["reports"]["weekly"][INVENTORY]
        self.assertEqual(entry["built"], "2026-12-21")
        self.assertEqual(entry["label"], "weekly, built 2026-12-21")
        self.assertEqual(entry["path"], "docs/reports/daily/CONTRACTS_2026-12-21.html")
        gone = missing["reports"]["weekly"][INVENTORY]
        self.assertIsNone(gone["built"])
        self.assertIn("not built yet", gone["label"])
        self.assertTrue(missing["ok"])  # no weekly copy is not a gateway fault


# A large body that is not one repeated byte, so a dropped or reordered chunk shows.
BIG_BODY = b"".join(b"%07d\n" % i for i in range(60000))  # 480,000 bytes


class _FakeSite(http.server.BaseHTTPRequestHandler):
    """Stands in for next dev on :3002. /big streams, /hang never answers."""
    seen_headers: list = []
    release = threading.Event()

    def do_GET(self):
        _FakeSite.seen_headers.append(dict(self.headers.items()))
        if self.path.startswith("/hang"):
            _FakeSite.release.wait(10)
            return
        if self.path.startswith("/big"):
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.end_headers()  # no Content-Length: close-delimited (HTTP/1.0)
            for start in range(0, len(BIG_BODY), 50000):
                self.wfile.write(BIG_BODY[start:start + 50000])
                self.wfile.flush()
            return
        body = b"ok"
        self.send_response(200)
        self.send_header("Content-Type", "text/x-component" if self.headers.get("RSC")
                         else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class ProxyTests(unittest.TestCase):
    def setUp(self):
        _FakeSite.seen_headers = []
        _FakeSite.release = threading.Event()
        self.site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), _FakeSite)
        self.site.daemon_threads = True
        threading.Thread(target=self.site.serve_forever, daemon=True).start()

    def tearDown(self):
        _FakeSite.release.set()
        self.site.shutdown()
        self.site.server_close()

    def _gateway(self, upstream=None, upstream_timeout=2.0):
        return MODULE.DynamicReportServer(
            ("127.0.0.1", 0), MODULE.Handler,
            repo_root=Path(tempfile.gettempdir()),
            upstream=upstream or f"http://127.0.0.1:{self.site.server_address[1]}",
            write_enabled=False, upstream_timeout=upstream_timeout)

    def _fetch(self, server, path, headers=None):
        worker = threading.Thread(target=server.handle_request, daemon=True)
        worker.start()
        url = f"http://127.0.0.1:{server.server_address[1]}{path}"
        request = urllib.request.Request(url, headers=headers or {})
        began = time.monotonic()
        try:
            with mock.patch.object(MODULE.Handler, "log_message"):
                try:
                    with urllib.request.urlopen(request, timeout=20) as response:
                        return (response.status, response.headers, response.read(),
                                time.monotonic() - began)
                except urllib.error.HTTPError as exc:
                    return exc.code, exc.headers, exc.read(), time.monotonic() - began
        finally:
            worker.join(timeout=10)
            server.server_close()

    def test_streamed_body_arrives_intact(self):
        status, _headers, body, _ = self._fetch(self._gateway(), "/big")
        self.assertEqual(status, 200)
        self.assertEqual(len(body), len(BIG_BODY))
        self.assertEqual(body, BIG_BODY)

    def test_content_length_passes_through(self):
        status, headers, body, _ = self._fetch(self._gateway(), "/small")
        self.assertEqual(status, 200)
        self.assertEqual(body, b"ok")
        self.assertEqual(headers.get("Content-Length"), "2")

    def test_next_navigation_headers_are_forwarded(self):
        sent = {"RSC": "1", "Next-Router-State-Tree": "%5B%22%22%5D",
                "Next-Router-Prefetch": "1", "Next-Url": "/docs/labtalk/stem/",
                "Next-Router-Segment-Prefetch": "/_tree"}
        status, headers, _body, _ = self._fetch(
            self._gateway(), "/docs/labtalk/overview/?_rsc=abc12", headers=sent)
        self.assertEqual(status, 200)
        self.assertEqual(headers.get("Content-Type"), "text/x-component")
        got = {k.lower(): v for k, v in _FakeSite.seen_headers[-1].items()}
        for key, value in sent.items():
            self.assertEqual(got.get(key.lower()), value, key)
        self.assertEqual(got.get("host"), f"127.0.0.1:{self.site.server_address[1]}")

    def test_hung_upstream_gives_504_page_within_timeout(self):
        status, headers, body, elapsed = self._fetch(
            self._gateway(upstream_timeout=1.0), "/hang")
        self.assertEqual(status, 504)
        self.assertIn("text/html", headers.get("Content-Type"))
        self.assertIn(b"Local website not answering", body)
        self.assertIn(b"start-ai.ps1 -Status", body)
        self.assertIn(b"/AI/", body)
        self.assertLess(elapsed, 5.0)

    def test_refused_upstream_gives_502_page(self):
        probe = socket.socket()
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
        probe.close()  # nothing listens here now
        status, headers, body, elapsed = self._fetch(
            self._gateway(upstream=f"http://127.0.0.1:{port}"), "/docs/")
        self.assertEqual(status, 502)
        self.assertIn("text/html", headers.get("Content-Type"))
        self.assertIn(b"is not reachable", body)
        self.assertIn(f"127.0.0.1:{port}".encode(), body)
        self.assertLess(elapsed, 8.0)


if __name__ == "__main__":
    unittest.main()
