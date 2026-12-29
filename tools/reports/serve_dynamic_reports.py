#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: serves the local AI reports, rebuilt in the background, and proxies the website
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/reports/serve_dynamic_reports.py [--upstream http://127.0.0.1:3002]
# invoked_by: start-ai.ps1, manual
"""Serve local AI operational reports dynamically and proxy the website.

A background thread runs the existing read-only report builder into a fresh
temporary staging directory at start-up and then every ``--refresh-seconds``.
When a build succeeds its pages replace the served copy in one step; when it
fails, the last good copy stays served and the error is reported by
``/AI/health``. Report requests never run the builder themselves: they answer at
once from the last good build, which reflects the DBF tables, authoritative
registry fragments, and AIF queue as of that build (its time is on every page),
without mutating flat registry build artifacts or ``docs/reports``.

Weekly reports are not rebuilt here. The Command Contract Inventory is built once a
week by the DotTalkDailyReports scheduled task (run_daily_reports.py, cadence
"weekly:mon"), so the background build passes ``--skip-weekly`` and the inventory
page is served from that run's newest dated copy in ``docs/reports/daily/``, labeled
"weekly, built <date>". Until the job has written one, the page says so (200, not an
error). /AI/health reports each weekly copy's own date under ``reports.weekly``.

Why not build per request (the earlier design): the full build grew to more than
a minute (about 74 s on 2026-12-19) while each request allowed 30 s and held one
lock, so every /AI page and /AI/health queued and then failed with 503.

Non-report requests are proxied to the local website development server. This
keeps the normal ``http://localhost:3000`` entry point while the reports remain
local-only and absent from public builds.

Usage:
    python tools/reports/serve_dynamic_reports.py
    python tools/reports/serve_dynamic_reports.py --upstream http://127.0.0.1:3002
"""

from __future__ import annotations

import argparse
import datetime as dt
import html
import http.client
import http.server
import ipaddress
import json
import re
import secrets
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

# The maintenance console (tools/dbf/maint_server.py) is mounted under /AI/console.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "dbf"))
import maint_server  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
import regression_index  # noqa: E402  (same dir; the live regression list surface)
import ws_proxy  # noqa: E402  (same dir; carries WebSocket upgrades to upstream)
import onboarding_view  # noqa: E402  (gateway-only; never a static report export)
import site_theme  # noqa: E402
import coordination_view  # noqa: E402  (gateway-only; private, never a static report export)
import ai_costs  # noqa: E402  (gateway-only; private readings, never a static report export)

# /AI is the new name for the local report/console surface; /reports is kept as a
# transitional alias so existing links and the site do not break during the rename.
REPORT_PREFIXES = ("/AI", "/reports")
CONSOLE_PREFIXES = ("/AI/console", "/reports/console")


REPORT_ALIASES = {
    "": "index.html",
    "index": "index.html",
    "index.html": "index.html",
    "AI_PORTAL_REPORT": "AI_PORTAL_REPORT.html",
    "AI_PORTAL_REPORT.html": "AI_PORTAL_REPORT.html",
    "BBS_BOARDS_REPORT": "BBS_BOARDS_REPORT.html",
    "BBS_BOARDS_REPORT.html": "BBS_BOARDS_REPORT.html",
    "BBS_ACCESS_REPORT": "BBS_ACCESS_REPORT.html",
    "BBS_ACCESS_REPORT.html": "BBS_ACCESS_REPORT.html",
    "AIF_RULINGS_REPORT": "AIF_RULINGS_REPORT.html",
    "AIF_RULINGS_REPORT.html": "AIF_RULINGS_REPORT.html",
    "OPEN_ITEMS_REPORT": "OPEN_ITEMS_REPORT.html",
    "OPEN_ITEMS_REPORT.html": "OPEN_ITEMS_REPORT.html",
    "open-items": "OPEN_ITEMS_REPORT.html",
    "CONTRACT_INVENTORY_REPORT": "CONTRACT_INVENTORY_REPORT.html",
    "CONTRACT_INVENTORY_REPORT.html": "CONTRACT_INVENTORY_REPORT.html",
    "contracts": "CONTRACT_INVENTORY_REPORT.html",
    "diagrams": "PROCESS_DIAGRAMS.html",
    "PROCESS_DIAGRAMS": "PROCESS_DIAGRAMS.html",
    "PROCESS_DIAGRAMS.html": "PROCESS_DIAGRAMS.html",
}

HOP_BY_HOP_HEADERS = {
    "connection",
    "keep-alive",
    "proxy-authenticate",
    "proxy-authorization",
    "te",
    "trailers",
    "transfer-encoding",
    "upgrade",
}


# Private like the onboarding view: served to this computer only, 404 to anyone else.
COSTS_PATH = "/AI/costs"
COORDINATION_PATH = "/AI/coordination"

NAV_CSS = """
.gateway-nav{position:sticky;top:0;z-index:9999;display:flex;flex-wrap:wrap;align-items:center;
gap:4px 16px;padding:8px 14px;background:var(--card);border-bottom:1px solid var(--border);
font-family:system-ui,-apple-system,sans-serif;font-size:14px}
.gateway-nav a{color:var(--brand);text-decoration:none}.gateway-nav a:hover{text-decoration:underline}
.gateway-nav .theme{margin-left:auto}
.band.live,.band.weekly{padding:9px 14px;border-radius:7px;background:var(--card);border:1px solid var(--green);color:var(--green)}
.band.weekly{border-color:var(--brand);color:var(--brand)}
"""
NAV_BAR = (
    '<div class="gateway-nav">'
    '<a href="/AI/">&#8962; Home</a>'
    '<a href="#" onclick="history.back();return false">&#8592; Back</a>'
    '<a href="/AI/regression">&#9635; Regression tests</a>'
    '</div>'
)


def inject_nav(text: str, *, show_onboarding: bool = False) -> str:
    """Insert a Home (/AI/) + Back bar, with the theme button, into generated report HTML.

    The maintenance console now carries its own full operational navigation and is
    served without this compatibility bar.
    """
    lower = text.lower()
    i = lower.find("<body")
    if i == -1:
        return text
    j = text.find(">", i)
    if j == -1:
        return text
    link = (f'<a href="{COORDINATION_PATH}">Coordination</a>'
            f'<a href="{COSTS_PATH}">AI costs</a>'
            f'<a href="{onboarding_view.ONBOARDING_PATH}">Onboarding</a>'
            if show_onboarding else "")
    nav = (
        f"<style>{site_theme.PALETTE}{site_theme.TOGGLE_CSS}{NAV_CSS}</style>"
        + NAV_BAR.removesuffix("</div>") + link + site_theme.TOGGLE_BUTTON + "</div>"
        + f"<script>{site_theme.TOGGLE_SCRIPT}</script>"
    )
    return text[: j + 1] + nav + text[j + 1 :]


def decorate_live_html(body: bytes, observed: str, *, show_onboarding: bool = False,
                       refresh_seconds: int | None = None) -> bytes:
    """Make build-time status visible without altering static export files."""
    text = body.decode("utf-8", "replace")
    cadence = (
        f"rebuilt in the background every {refresh_seconds} s"
        if refresh_seconds else "rebuilt in the background"
    )
    banner = (
        '<div class="band live">LIVE LOCAL VIEW -- built from current canonical '
        f'state at <code>{observed}</code>; {cadence}. Reload to re-read after '
        'the next build (/AI/health shows build status).'
        '</div>'
    )
    marker = '<div class="wrap"'
    start = text.lower().find(marker)
    if start != -1:
        opening_end = text.find(">", start)
        if opening_end != -1:
            text = text[: opening_end + 1] + banner + text[opening_end + 1 :]
    return inject_nav(text, show_onboarding=show_onboarding).encode("utf-8")


def local_onboarding_request(bind: str, peer: str, hosts: list[str]) -> bool:
    """Keep this view on the loopback gateway, including the HTTP Host boundary."""
    if len(hosts) != 1 or not re.fullmatch(
        r"(?:localhost|127\.0\.0\.1|\[::1\])(?::[0-9]{1,5})?", hosts[0], re.IGNORECASE
    ):
        return False
    return ipaddress.ip_address(bind).is_loopback and ipaddress.ip_address(peer).is_loopback


def console_prefix_for_path(raw_path: str) -> str | None:
    """Return the console prefix (/AI/console or /reports/console) this path is under."""
    path = urllib.parse.urlsplit(raw_path).path
    for pre in CONSOLE_PREFIXES:
        if path == pre or path.startswith(pre + "/"):
            return pre
    return None


def report_name_for_path(raw_path: str) -> str | None:
    path = urllib.parse.urlsplit(raw_path).path
    for pre in REPORT_PREFIXES:
        if path in {pre, pre + "/"}:
            return "index.html"
        if path.startswith(pre + "/"):
            relative = urllib.parse.unquote(path[len(pre) + 1 :]).strip("/")
            if relative.startswith("console"):
                return None  # console is handled by the console routes, not a report
            return REPORT_ALIASES.get(relative)
    return None


# Pages the scheduled run builds weekly (build_reports.py --skip-weekly skips them, by
# run_daily_reports.py's REPORTS cadence) -> the prefix of that run's dated copies in
# docs/reports/daily/ (build_contract_inventory_report.py --daily writes
# CONTRACTS_<date>.html).
WEEKLY_PAGES = {
    "CONTRACT_INVENTORY_REPORT.html": ("Command Contract Inventory", "CONTRACTS_"),
}
WEEKLY_JOB = "the DotTalkDailyReports scheduled task (run_daily_reports.py)"
_DATED = re.compile(r"(\d{4}-\d{2}-\d{2})\.html$")


def latest_weekly_copy(repo_root: Path, name: str) -> tuple[Path, str] | None:
    """(path, built date) of the newest dated copy the scheduled run wrote, or None."""
    prefix = WEEKLY_PAGES[name][1]
    daily = repo_root / "docs" / "reports" / "daily"
    best: tuple[str, Path] | None = None
    if daily.is_dir():
        for path in daily.glob(prefix + "*.html"):
            m = _DATED.search(path.name)
            if m and path.name == f"{prefix}{m.group(1)}.html" and path.is_file():
                try:
                    dt.date.fromisoformat(m.group(1))
                except ValueError:
                    continue
                if best is None or m.group(1) > best[0]:
                    best = (m.group(1), path)
    return None if best is None else (best[1], best[0])


def weekly_status(repo_root: Path) -> dict:
    """/AI/health: each weekly page's served copy and its own built date."""
    status = {}
    for name, (title, _prefix) in WEEKLY_PAGES.items():
        found = latest_weekly_copy(repo_root, name)
        if found is None:
            status[name] = {"title": title, "cadence": "weekly", "built": None,
                            "path": None, "label": "not built yet; the weekly job "
                            "builds it on Mondays"}
        else:
            path, built = found
            status[name] = {"title": title, "cadence": "weekly", "built": built,
                            "path": path.relative_to(repo_root).as_posix(),
                            "label": f"weekly, built {built}"}
    return status


def decorate_weekly_html(body: bytes, built: str, *, show_onboarding: bool = False) -> bytes:
    """Label a scheduled weekly copy with its own date, not the live build's."""
    text = body.decode("utf-8", "replace")
    banner = (
        '<div class="band weekly">WEEKLY REPORT -- weekly, built '
        f'<code>{html.escape(built)}</code> by {WEEKLY_JOB}. The live view serves '
        'this copy and does not rebuild it; the job builds it on Mondays.'
        '</div>'
    )
    marker = '<div class="wrap"'
    start = text.lower().find(marker)
    if start != -1:
        opening_end = text.find(">", start)
        if opening_end != -1:
            text = text[: opening_end + 1] + banner + text[opening_end + 1 :]
    return inject_nav(text, show_onboarding=show_onboarding).encode("utf-8")


def weekly_not_built_html(name: str, *, show_onboarding: bool = False) -> bytes:
    title = WEEKLY_PAGES[name][0]
    page = site_theme.page(
        f'{title} -- not built yet',
        f'<h1>{html.escape(title)}: not built yet</h1>'
        f'<p>The weekly job builds it on Mondays: {WEEKLY_JOB}, which writes a dated '
        'copy to <code>docs/reports/daily/</code>. No copy is there yet. The live view '
        'serves that copy and does not rebuild this report itself.</p>'
        '<p><a href="/AI/health">/AI/health</a> shows its status under '
        '<code>reports.weekly</code>.</p>'
    )
    return inject_nav(page, show_onboarding=show_onboarding).encode("utf-8")


def report_builder_command(repo_root: Path, out: Path) -> list[str]:
    """Build live reports from authoritative fragments, never reviewed snapshots.

    --skip-weekly: weekly reports come from the scheduled run (WEEKLY_PAGES)."""
    builder = repo_root / "tools" / "reports" / "build_reports.py"
    return [
        sys.executable,
        str(builder),
        "--root",
        str(repo_root),
        "--out",
        str(out),
        "--source",
        "fragments",
        "--skip-weekly",
    ]


def health_status_code(payload: dict) -> int:
    return 200 if payload.get("ok") else 503


class ReportsNotReady(RuntimeError):
    """No build has finished yet; the request should retry shortly."""


DEFAULT_REFRESH_SECONDS = 300
DEFAULT_BUILD_TIMEOUT = 600
DEFAULT_UPSTREAM_TIMEOUT = 120  # first byte from the website; a first next-dev compile is slow
UPSTREAM_CONNECT_TIMEOUT = 5
PROXY_CHUNK = 64 * 1024
BUILDING_RELOAD_SECONDS = 15


def _utc_stamp(moment: dt.datetime) -> str:
    return moment.strftime("%Y-%m-%dT%H:%M:%SZ")


class DynamicReportServer(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = False

    def __init__(self, address, handler, *, repo_root: Path, upstream: str,
                 write_enabled: bool = False,
                 refresh_seconds: int = DEFAULT_REFRESH_SECONDS,
                 build_timeout: int = DEFAULT_BUILD_TIMEOUT,
                 upstream_timeout: float = DEFAULT_UPSTREAM_TIMEOUT,
                 connect_timeout: float = UPSTREAM_CONNECT_TIMEOUT):
        super().__init__(address, handler)
        self.upstream_timeout = upstream_timeout
        self.connect_timeout = connect_timeout
        self.repo_root = repo_root
        self.upstream = upstream.rstrip("/")
        self.write_enabled = write_enabled  # console Execute on the shared surface
        self.write_token = secrets.token_urlsafe(32) if write_enabled else ""
        self.started_at = dt.datetime.now(dt.timezone.utc)
        self.refresh_seconds = refresh_seconds
        self.build_timeout = build_timeout
        # build_lock: one build at a time. state_lock: guards the served snapshot
        # and the status fields below; it is never held while a build runs, so a
        # request never waits on the builder.
        self.build_lock = threading.Lock()
        self.state_lock = threading.Lock()
        self.reports: dict[str, bytes] = {}
        self.last_render_at = ""      # built_at of the copy being served
        self.last_render_error = ""   # error of the most recent build, "" if it succeeded
        self.last_build_seconds: float | None = None
        self.last_attempt_at = ""
        self.building = False
        self.next_build_at = ""
        self._stop = threading.Event()
        self._builder_thread: threading.Thread | None = None

    def build_reports_once(self) -> bool:
        """Run the builder into a staging directory; swap it in only on success."""
        with self.build_lock:
            began = dt.datetime.now(dt.timezone.utc)
            with self.state_lock:
                self.building = True
                self.last_attempt_at = _utc_stamp(began)
            clock = time.monotonic()
            try:
                with tempfile.TemporaryDirectory(prefix="dottalk-live-reports-") as temporary:
                    out = Path(temporary) / "out"
                    out.mkdir()
                    log_path = Path(temporary) / "builder.log"
                    # Output goes to a file, not a pipe: on Windows a pipe held open
                    # by a grandchild keeps communicate() waiting past the timeout.
                    with open(log_path, "w+", encoding="utf-8", errors="replace") as log:
                        completed = subprocess.run(
                            report_builder_command(self.repo_root, out),
                            cwd=self.repo_root,
                            stdout=log,
                            stderr=subprocess.STDOUT,
                            timeout=self.build_timeout,
                            check=False,
                        )
                        log.seek(0)
                        detail = log.read().strip()
                    if completed.returncode != 0:
                        raise RuntimeError(
                            detail[-2000:] or f"report builder exited {completed.returncode}"
                        )
                    pages = {p.name: p.read_bytes() for p in out.glob("*.html")}
                    if "index.html" not in pages:
                        raise RuntimeError("report builder did not emit index.html")
                built_at = _utc_stamp(dt.datetime.now(dt.timezone.utc))
                with self.state_lock:
                    self.reports = pages
                    self.last_render_at = built_at
                    self.last_render_error = ""
                    self.last_build_seconds = round(time.monotonic() - clock, 1)
                return True
            except Exception as exc:  # noqa: BLE001 -- keep the last good copy
                with self.state_lock:
                    self.last_render_error = f"{type(exc).__name__}: {exc}"
                    self.last_build_seconds = round(time.monotonic() - clock, 1)
                return False
            finally:
                with self.state_lock:
                    self.building = False

    def _builder_loop(self):
        while not self._stop.is_set():
            self.build_reports_once()
            nxt = dt.datetime.now(dt.timezone.utc) + dt.timedelta(seconds=self.refresh_seconds)
            with self.state_lock:
                self.next_build_at = _utc_stamp(nxt)
            if self._stop.wait(self.refresh_seconds):
                break

    def start_background_builder(self) -> threading.Thread:
        thread = threading.Thread(target=self._builder_loop, name="report-builder",
                                  daemon=True)
        self._builder_thread = thread
        thread.start()
        return thread

    def stop_background_builder(self):
        self._stop.set()

    def render_report(self, name: str, *, show_onboarding: bool = False) -> tuple[bytes, str]:
        """Serve a page from the last good build. Never runs the builder.

        A weekly page comes from the scheduled run's newest copy instead, so it is
        served even before the first live build finishes."""
        if name in WEEKLY_PAGES:
            found = latest_weekly_copy(self.repo_root, name)
            if found is None:
                return weekly_not_built_html(name, show_onboarding=show_onboarding), "not built"
            path, built = found
            return (decorate_weekly_html(path.read_bytes(), built,
                                         show_onboarding=show_onboarding), built)
        with self.state_lock:
            raw = self.reports.get(name)
            built_at = self.last_render_at
            have_any = bool(self.reports)
            error = self.last_render_error
        if raw is None:
            if not have_any:
                raise ReportsNotReady(
                    "reports are building; the first build has not finished yet"
                    + (f" (last attempt failed: {error})" if error else "")
                )
            raise RuntimeError(f"report builder did not emit {name}")
        body = decorate_live_html(raw, built_at, show_onboarding=show_onboarding,
                                  refresh_seconds=self.refresh_seconds)
        return body, built_at

    def health_payload(self) -> dict:
        """Status only -- this never builds, so it always answers at once."""
        upstream_ok = False
        upstream_error = ""
        try:
            request = urllib.request.Request(self.upstream + "/", method="HEAD")
            with urllib.request.urlopen(request, timeout=2) as response:
                upstream_ok = 200 <= response.status < 500
        except (OSError, urllib.error.URLError) as exc:
            upstream_error = str(exc)
        registries = maint_server._registry_health(self.repo_root)
        with self.state_lock:
            built_at = self.last_render_at
            error = self.last_render_error
            reports = {
                "ready": bool(self.reports),
                "building": self.building,
                "built_at": built_at,
                "build_seconds": self.last_build_seconds,
                "last_attempt_at": self.last_attempt_at,
                "error": error,
                "next_build_at": self.next_build_at,
                "refresh_seconds": self.refresh_seconds,
                "build_timeout_seconds": self.build_timeout,
            }
        reports["weekly"] = weekly_status(self.repo_root)
        # A first build still in progress is not a fault; a failed build is.
        healthy = bool(upstream_ok and registries.get("ok") and not error)
        return {
            "ok": healthy,
            "mode": "live-development",
            "report_source": "authoritative registry fragments",
            "snapshot_source": "reviewed flat registries",
            "execute_enabled": self.write_enabled,
            "started_at": _utc_stamp(self.started_at),
            "last_render_at": built_at,
            "last_render_error": error,
            "reports": reports,
            "upstream": {
                "url": self.upstream,
                "ok": upstream_ok,
                "error": upstream_error,
            },
            "registries": registries,
        }

    def handle_error(self, request, client_address):
        """Client aborts get one line; every other exception keeps its traceback.

        Navigation, reload, and the Turbopack overlay polling /_next/webpack-hmr all
        cancel in-flight responses. Those are not gateway faults. A traceback per
        abort buries the failures that matter -- notably the clean 502 raised when
        the upstream website is actually down.
        """
        exc = sys.exc_info()[1]
        if isinstance(exc, (ConnectionAbortedError, ConnectionResetError,
                            BrokenPipeError)):
            sys.stdout.write(
                f"{dt.datetime.now():%Y-%m-%d %H:%M:%S} {client_address[0]} "
                f"client aborted ({type(exc).__name__})\n"
            )
            sys.stdout.flush()
            return
        super().handle_error(request, client_address)


class Handler(http.server.BaseHTTPRequestHandler):
    server: DynamicReportServer

    def do_GET(self):
        # A WebSocket handshake is a GET carrying `Upgrade: websocket`, and it
        # must leave the HTTP path BEFORE _dispatch, which proxies via urllib
        # and cannot represent 101 Switching Protocols. Dropping it is silent:
        # `next dev`'s HMR socket never connects and React never hydrates behind
        # the gateway, with no error anywhere. See tools/reports/ws_proxy.py.
        if ws_proxy.try_proxy_upgrade(self, self.server.upstream):
            return
        self._dispatch(include_body=True)

    def do_HEAD(self):
        self._dispatch(include_body=False)

    def do_POST(self):
        cpre = console_prefix_for_path(self.path)
        path = urllib.parse.urlsplit(self.path).path
        if cpre is not None and path == cpre + "/api/op":
            try:
                maint_server.require_local_json(self.headers, self.server.write_token)
                n = int(self.headers.get("Content-Length", 0))
                body = json.loads(self.rfile.read(n) or b"{}")
                with maint_server.WRITE_LOCK:
                    res = maint_server._do_op(body, write_enabled=self.server.write_enabled)
                self._send_json(200, res)
            except (maint_server.crud.CrudError, KeyError) as exc:
                self._send_json(400, {"ok": False, "error": str(exc)})
            except Exception as exc:  # noqa: BLE001
                self._send_json(500, {"ok": False, "error": f"{type(exc).__name__}: {exc}"})
            return
        self.send_error(404, "Unknown endpoint")

    def _write(self, body: bytes) -> bool:
        """Write a response body. Returns False if the client hung up first.

        Every response path routes through here so an aborted client produces one
        log line instead of a traceback. Real write errors still raise.
        """
        try:
            self.wfile.write(body)
            return True
        except (ConnectionAbortedError, ConnectionResetError, BrokenPipeError):
            self.log_message('client closed connection during "%s"', self.path)
            return False

    def _dispatch(self, *, include_body: bool):
        path = urllib.parse.urlsplit(self.path).path
        if path.rstrip("/") == onboarding_view.ONBOARDING_PATH:
            self._serve_onboarding(include_body=include_body)
            return
        if path.rstrip("/") in ("/AI/health", "/reports/health"):
            payload = self.server.health_payload()
            self._send_json(
                health_status_code(payload),
                payload,
                include_body=include_body,
            )
            return
        if path.rstrip("/") in ("/AI/regression", "/reports/regression"):
            self._serve_regression(include_body=include_body)
            return
        if path.rstrip("/") in (COSTS_PATH, "/reports/costs"):
            self._serve_costs(include_body=include_body)
            return
        if path.rstrip("/") in (COORDINATION_PATH, "/reports/coordination"):
            self._serve_coordination(include_body=include_body)
            return
        if path.startswith("/AI/script/") or path.startswith("/reports/script/"):
            self._serve_script(path, include_body=include_body)
            return
        cpre = console_prefix_for_path(self.path)
        if cpre is not None:
            self._serve_console(cpre, include_body=include_body)
            return
        name = report_name_for_path(self.path)
        if name is not None:
            self._serve_report(name, include_body=include_body)
            return
        path = urllib.parse.urlsplit(self.path).path
        if any(path.startswith(pre + "/") for pre in REPORT_PREFIXES):
            self.send_error(404, "Unknown local report")
            return
        self._proxy(include_body=include_body)

    def _onboarding_is_local(self) -> bool:
        return local_onboarding_request(
            self.server.server_address[0], self.client_address[0],
            self.headers.get_all("Host", []),
        )

    def _serve_onboarding(self, *, include_body: bool):
        if not self._onboarding_is_local():
            self.send_error(404, "Unknown local report")
            return
        try:
            html = onboarding_view.render(self.server.repo_root)
        except (OSError, ValueError, KeyError) as exc:
            self.log_error("onboarding sources unavailable: %s", exc)
            self.send_error(503, "Local onboarding sources unavailable")
            return
        self._send_html(200, html, include_body=include_body, onboarding=True)

    def _serve_console(self, cpre: str, *, include_body: bool):
        path = urllib.parse.urlsplit(self.path).path
        api_prefix = cpre + "/api"
        if path in (cpre, cpre + "/", cpre + "/index.html"):
            html = maint_server.render_page(
                api_prefix,
                self.server.write_enabled,
                self.server.write_token,
            )
            self._send_html(200, html, include_body=include_body)
            return
        if path == api_prefix or path.startswith(api_prefix + "/"):
            sub = urllib.parse.unquote(path[len(api_prefix):]).strip("/")
            try:
                if sub == "tables":
                    self._send_json(
                        200,
                        maint_server._tables_payload(
                            self.server.repo_root,
                            write_enabled=self.server.write_enabled,
                        ),
                        include_body=include_body,
                    )
                elif sub.startswith("table/"):
                    tname = sub[len("table/"):]
                    deleted = urllib.parse.parse_qs(
                        urllib.parse.urlsplit(self.path).query).get("deleted", ["0"])[0] == "1"
                    self._send_json(200, maint_server._table_payload(tname, deleted),
                                    include_body=include_body)
                else:
                    self.send_error(404, "Unknown console API")
            except (maint_server.crud.CrudError, KeyError) as exc:
                self._send_json(400, {"error": str(exc)}, include_body=include_body)
            except Exception as exc:  # noqa: BLE001
                self._send_json(500, {"error": f"{type(exc).__name__}: {exc}"},
                                include_body=include_body)
            return
        self.send_error(404, "Unknown console path")

    def _send_json(self, code, obj, *, include_body: bool = True):
        body = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if include_body:
            self._write(body)

    def _send_html(self, code, html, *, include_body: bool = True, onboarding: bool = False):
        body = html.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        if onboarding:
            self.send_header(
                "Content-Security-Policy",
                onboarding_view.CONTENT_SECURITY_POLICY,
            )
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if include_body:
            self._write(body)

    def _serve_report(self, name: str, *, include_body: bool):
        try:
            body, observed = self.server.render_report(
                name, show_onboarding=self._onboarding_is_local()
            )
        except ReportsNotReady as exc:
            # An HTML page that reloads itself: browsers ignore Retry-After on a
            # page, so the plain-text answer sat on "building" until a manual
            # reload (owner report 2026-12-19). Retry-After stays for scripts.
            message = (
                '<!doctype html><html><head><meta charset="utf-8">'
                f'<meta http-equiv="refresh" content="{BUILDING_RELOAD_SECONDS}">'
                '<title>Reports are building</title></head>'
                '<body style="font-family:system-ui,-apple-system,sans-serif;'
                'max-width:40rem;margin:3rem auto;padding:0 1rem">'
                '<h1>Reports are building</h1>'
                f'<p>{html.escape(str(exc))}</p>'
                f'<p>This page reloads itself every {BUILDING_RELOAD_SECONDS} s. '
                '<a href="/AI/health">/AI/health</a> shows progress.</p>'
                '</body></html>'
            ).encode("utf-8", "replace")
            self.send_response(503)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Retry-After", str(BUILDING_RELOAD_SECONDS))
            self.send_header("Content-Length", str(len(message)))
            self.end_headers()
            if include_body:
                self._write(message)
            return
        except (OSError, RuntimeError, subprocess.SubprocessError) as exc:
            message = (
                "Dynamic report generation failed.\n\n"
                f"{type(exc).__name__}: {exc}\n"
            ).encode("utf-8", "replace")
            self.send_response(503)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(message)))
            self.end_headers()
            if include_body:
                self._write(message)
            return

        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store, max-age=0")
        self.send_header("Pragma", "no-cache")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-DotTalk-Report-Mode",
                         "weekly-copy" if name in WEEKLY_PAGES else "background-build")
        self.send_header("X-DotTalk-Report-Observed-At", observed)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if include_body:
            self._write(body)

    def _serve_regression(self, *, include_body: bool):
        """Live regression list, generated from the engine registry at request time."""
        try:
            sha = regression_index._default_sha(self.server.repo_root)
            frag = regression_index.render_html(
                self.server.repo_root, sha,
                script_href=lambda rel: "/AI/script/" + rel)
        except (OSError, RuntimeError) as exc:
            self.send_error(503, f"regression index failed: {exc}")
            return
        page = site_theme.page('Regression tests -- REGRESSION LIST', frag)
        self._send_html(200, inject_nav(page), include_body=include_body)

    def _serve_costs(self, *, include_body: bool):
        """The AI cost log, read from its x64 tables at request time."""
        if not self._onboarding_is_local():
            self.send_error(404, "Unknown local report")
            return
        try:
            frag = ai_costs.render(self.server.repo_root)
        except (OSError, ValueError, KeyError) as exc:
            self.log_error("AI cost log unavailable: %s", exc)
            self.send_error(503, "AI cost log unavailable")
            return
        page = site_theme.page("AI costs", frag)
        self._send_html(200, inject_nav(page, show_onboarding=True), include_body=include_body)

    def _serve_coordination(self, *, include_body: bool):
        """The work queues, checks, hand-offs and claims, read from their own files at request time."""
        if not self._onboarding_is_local():
            self.send_error(404, "Unknown local report")
            return
        page = site_theme.page("Coordination", coordination_view.render(self.server.repo_root))
        self._send_html(200, inject_nav(page, show_onboarding=True), include_body=include_body)

    def _serve_script(self, path: str, *, include_body: bool):
        """Serve a real regression script read-only from dottalkpp/data/scripts, so the
        list links open the actual on-disk file (untracked canaries included). Path
        traversal outside the script root is rejected."""
        rel = ""
        for pre in ("/AI/script/", "/reports/script/"):
            if path.startswith(pre):
                rel = urllib.parse.unquote(path[len(pre):])
                break
        base = (self.server.repo_root / "dottalkpp" / "data" / "scripts").resolve()
        target = (base / rel).resolve()
        try:
            target.relative_to(base)
        except ValueError:
            self.send_error(403, "outside the script root")
            return
        if not target.is_file():
            self.send_error(404, "no such script")
            return
        body = target.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if include_body:
            self._write(body)

    def _upstream_down(self, code: int, error: str, *, include_body: bool):
        """A small HTML page for a website upstream that is refused (502) or hung (504)."""
        what = ("is not answering: it accepted the connection but sent nothing back"
                if code == 504 else "is not reachable")
        page = site_theme.page(
            'Local website not answering',
            '<h1>Local website not answering</h1>'
            f'<p>The local website (next dev on :3002) {html.escape(what)}.</p>'
            '<p><a href="/AI/">/AI/</a> still works; it is served by this gateway.</p>'
            "<p>Fix: close the :3002 window and this gateway's :3000 window, then run "
            '<code>.\\start-ai.ps1</code> again from D:\\code\\ccode (it refuses a port that '
            'is still occupied). Check first with <code>.\\start-ai.ps1 -Status</code>.</p>'
            f'<p>Upstream: <code>{html.escape(self.server.upstream + self.path)}</code><br>'
            f'Error: <code>{html.escape(error)}</code></p>'
        )
        self.log_message("upstream %d for %s: %s", code, self.path, error)
        self._send_html(code, page, include_body=include_body)

    def _proxy(self, *, include_body: bool):
        """Pass a request to the website upstream and stream its answer back.

        Connect is short (connect_timeout); the first byte may take
        upstream_timeout, because a first `next dev` compile can be slow. The
        body is relayed in chunks as it arrives, never buffered whole. All
        request headers pass except hop-by-hop ones and Host: Next.js client
        navigation needs RSC, Next-Router-State-Tree, Next-Url and the
        prefetch headers. Accept-Encoding passes too, and the body is relayed
        byte for byte with its Content-Encoding.
        """
        split = urllib.parse.urlsplit(self.server.upstream)
        conn_cls = (http.client.HTTPSConnection if split.scheme == "https"
                    else http.client.HTTPConnection)
        conn = conn_cls(split.hostname, split.port,
                        timeout=self.server.connect_timeout)
        dropped = set(HOP_BY_HOP_HEADERS) | {"host", "proxy-connection", "content-length"}
        for token in self.headers.get("Connection", "").split(","):
            if token.strip():
                dropped.add(token.strip().lower())
        headers = {}
        for key, value in self.headers.items():
            if key.lower() not in dropped:
                headers[key] = value
        headers["Host"] = split.netloc
        headers["Connection"] = "close"
        method = "GET" if include_body else "HEAD"
        try:
            try:
                conn.connect()
            except OSError as exc:
                self._upstream_down(502, f"{type(exc).__name__}: {exc}",
                                    include_body=include_body)
                return
            conn.sock.settimeout(self.server.upstream_timeout)
            try:
                conn.request(method, self.path, headers=headers)
                response = conn.getresponse()
            except (TimeoutError, OSError) as exc:  # socket.timeout is TimeoutError
                code = 504 if isinstance(exc, TimeoutError) else 502
                detail = (f"no answer within {self.server.upstream_timeout} s"
                          if code == 504 else f"{type(exc).__name__}: {exc}")
                self._upstream_down(code, detail, include_body=include_body)
                return
            except http.client.HTTPException as exc:
                self._upstream_down(502, f"{type(exc).__name__}: {exc}",
                                    include_body=include_body)
                return

            self.send_response(response.status)
            length = None
            for key, value in response.getheaders():
                lower = key.lower()
                if lower in HOP_BY_HOP_HEADERS:
                    continue
                if lower == "content-length":
                    length = value
                    continue
                self.send_header(key, value)
            if length is not None:
                self.send_header("Content-Length", length)
            # Without a length the body is close-delimited, which is valid for
            # this HTTP/1.0 handler; with one, closing afterwards is harmless.
            self.send_header("Connection", "close")
            self.close_connection = True
            self.end_headers()
            if not include_body:
                return
            try:
                while True:
                    chunk = response.read1(PROXY_CHUNK) if hasattr(response, "read1") \
                        else response.read(PROXY_CHUNK)
                    if not chunk:
                        break
                    if not self._write(chunk):
                        return
                    self.wfile.flush()
            except (TimeoutError, OSError, http.client.HTTPException) as exc:
                # Headers are already sent; all we can do is stop and close.
                self.log_message("upstream body for %s stopped: %s", self.path, exc)
        finally:
            conn.close()

    def log_message(self, fmt: str, *args):
        timestamp = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        sys.stdout.write(f"{timestamp} {self.client_address[0]} {fmt % args}\n")
        sys.stdout.flush()


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--root",
        default=str(Path(__file__).resolve().parents[2]),
        help="DotTalk++ repository root",
    )
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=3000)
    parser.add_argument("--upstream", default="http://127.0.0.1:3002")
    parser.add_argument("--enable-write", action="store_true",
                        help="allow the mounted /AI/console to EXECUTE writes (mutate the "
                             "store). Off by default: the shared surface is read + emit only.")
    parser.add_argument("--refresh-seconds", type=int, default=DEFAULT_REFRESH_SECONDS,
                        help="seconds between background report builds "
                             f"(default {DEFAULT_REFRESH_SECONDS})")
    parser.add_argument("--build-timeout", type=int, default=DEFAULT_BUILD_TIMEOUT,
                        help="seconds one report build may run before it is stopped "
                             f"(default {DEFAULT_BUILD_TIMEOUT})")
    parser.add_argument("--upstream-timeout", type=float, default=DEFAULT_UPSTREAM_TIMEOUT,
                        help="seconds to wait for the website upstream's first byte before "
                             "answering 504 (default %(default)s; connect allows "
                             f"{UPSTREAM_CONNECT_TIMEOUT} s)")
    return parser.parse_args(argv)


def main(argv=None) -> int:
    args = parse_args(argv)
    if args.enable_write and not maint_server.is_loopback_host(args.bind):
        print("write-enabled gateway must bind to loopback", file=sys.stderr)
        return 2
    root = Path(args.root).resolve()
    builder = root / "tools" / "reports" / "build_reports.py"
    if not builder.is_file():
        print(f"missing report builder: {builder}", file=sys.stderr)
        return 2
    try:
        server = DynamicReportServer(
            (args.bind, args.port),
            Handler,
            repo_root=root,
            upstream=args.upstream,
            write_enabled=args.enable_write,
            refresh_seconds=max(10, args.refresh_seconds),
            build_timeout=max(30, args.build_timeout),
            upstream_timeout=max(1.0, args.upstream_timeout),
        )
    except OSError as exc:
        print(f"cannot bind gateway to {args.bind}:{args.port}: {exc}", file=sys.stderr)
        return 2
    mode = "READ + EMIT + EXECUTE" if args.enable_write else "READ + EMIT (execute disabled)"
    print(
        f"Dynamic local AI views:  http://{args.bind}:{args.port}/AI/   (alias: /reports/)\n"
        f"Maintenance console:     http://{args.bind}:{args.port}/AI/console   [{mode}]\n"
        f"Website upstream:        {args.upstream}  (first-byte timeout "
        f"{server.upstream_timeout:g} s)\n"
        f"Reports rebuild in the background every {server.refresh_seconds} s "
        f"(build timeout {server.build_timeout} s); pages serve the last good build."
    )
    server.start_background_builder()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.stop_background_builder()
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
