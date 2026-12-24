"""Proof that the onboarding page reads live local sources without publishing them."""

import base64
import hashlib
import http.client
import re
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock


REPORTS = Path(__file__).resolve().parents[1]
if str(REPORTS) not in sys.path:
    sys.path.insert(0, str(REPORTS))
import onboarding_view as view
import serve_dynamic_reports as gateway


class OnboardingViewTests(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.repo = Path(workspace.name)
        self.put(view.SEED, "Getting started: <script>untrusted</script>")
        self.put(view.LAWS, "Rules for people and agents")
        self.put(view.SNAPSHOT, "Branch: development")
        self.put(view.recall.REGISTRY, f"""entry_path:
  - path: {view.SEED}
  - path: {view.LAWS}
  - path: {view.SNAPSHOT}
triggers:
  - id: trigger.onboard
    label: start cold
  - id: trigger.review
    label: review a lane
nodes:
  - id: seed
    tier: 1
    path: {view.SEED}
  - id: laws
    tier: 1
    path: {view.LAWS}
  - id: state
    tier: 0
    path: {view.SNAPSHOT}
  - id: reference
    tier: 2
    label: Lane doctrine
    path: docs/lane.md
    anchor: Approval
edges:
  - {{from: trigger.onboard, to: seed, type: fires_at}}
  - {{from: trigger.review, to: reference, type: fires_at}}
""")

    def put(self, relative, text):
        path = self.repo / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_three_tiers_come_from_local_sources(self):
        rendered = view.render(self.repo)
        for tier in (0, 1, 2):
            self.assertIn(f'<section id="tier-{tier}">', rendered)
        order = rendered.split("<ol>", 1)[1].split("</ol>", 1)[0]
        self.assertLess(order.index("#tier-1-seed"), order.index("#agent-laws"))
        self.assertLess(order.index("#agent-laws"), order.index("#tier-0-snapshot"))
        self.assertIn("&lt;script&gt;untrusted&lt;/script&gt;", rendered)
        self.assertNotIn("<script>untrusted", rendered)
        self.assertIn("Rules for people and agents", rendered)
        self.assertIn("Branch: development", rendered)
        self.assertIn("Lane doctrine", rendered)
        self.assertIn("review a lane", rendered)
        self.assertIn("docs/lane.md", rendered)
        self.assertIn("Approval", rendered)

    def test_reloading_rereads_but_does_not_regenerate_snapshot(self):
        self.put(view.SNAPSHOT, "Branch: rendered again")
        self.assertIn("Branch: rendered again", view.render(self.repo))
        self.assertEqual((self.repo / view.SNAPSHOT).read_text(), "Branch: rendered again")
        (self.repo / view.SNAPSHOT).unlink()
        self.assertIn("Source unavailable in this checkout", view.render(self.repo))
        self.assertFalse((self.repo / view.SNAPSHOT).exists())

    def test_snapshot_is_compared_with_the_checkout(self):
        commit = "1ea31508c7" + "0" * 30
        self.put(".git/HEAD", "ref: refs/heads/development\n")
        self.put(".git/packed-refs", f"# pack-refs\n{commit} refs/heads/development\n")
        snapshot = "    branch : {}\n    HEAD : {}  (2026-12-24)\n    generated_utc : 2026-12-24T17:35:51Z\n"
        self.put(view.SNAPSHOT, snapshot.format("development", commit[:10]))
        self.assertIn("matches this checkout", view.render(self.repo))
        self.put(view.SNAPSHOT, snapshot.format("old/lane", "48ff7621c"))
        rendered = view.render(self.repo)
        self.assertIn("not from this commit", rendered)
        self.assertIn(commit[:10], rendered)
        (self.repo / ".git/packed-refs").unlink()
        self.assertIn("could not be compared", view.render(self.repo))

    def test_checkout_head_reads_loose_refs_and_worktrees(self):
        self.put("main/.git/refs/heads/lane", "a" * 40 + "\n")
        self.put("main/.git/worktrees/wt/HEAD", "ref: refs/heads/lane\n")
        self.put("main/.git/worktrees/wt/commondir", "../..\n")
        self.put("wt/.git", f"gitdir: {self.repo / 'main/.git/worktrees/wt'}\n")
        self.assertEqual(view.checkout_head(self.repo / "wt"), ("lane", "a" * 40))

    def test_theme_rules(self):
        blocks = re.findall(r"^(:root|html\.dark) \{\n(.*?)\n\}", view.STYLE, re.MULTILINE | re.DOTALL)
        light, dark = (dict(re.findall(r"--(\w+): (#[0-9a-f]{6});", body)) for _, body in blocks)
        self.assertEqual(set(light), set(dark))
        rules = view.STYLE.split("html.dark {", 1)[1].split("\n}", 1)[1]
        self.assertEqual(re.findall(r"#[0-9a-fA-F]{3,8}\b|rgba?\(", rules), [])
        self.assertLessEqual(set(re.findall(r"var\(--(\w+)\)", rules)), set(light))

        def luminance(value):
            channels = [int(value[i:i + 2], 16) / 255 for i in (1, 3, 5)]
            channels = [c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
            return sum(w * c for w, c in zip((0.2126, 0.7152, 0.0722), channels))

        for name, theme in (("light", light), ("dark", dark)):
            for fg, bg in (("fg", "bg"), ("fg", "card"), ("muted", "bg"), ("muted", "card"),
                           ("brand", "bg"), ("brand", "card"), ("green", "card"), ("bg", "brand")):
                with self.subTest(theme=name, fg=fg, bg=bg):
                    low, high = sorted((luminance(theme[fg]), luminance(theme[bg])))
                    self.assertGreaterEqual((high + 0.05) / (low + 0.05), 4.5)
        rendered = view.render(self.repo)
        self.assertLess(rendered.index("localStorage.getItem('theme')"), rendered.index("<style>"))
        self.assertIn("localStorage.setItem('theme'", rendered)

    def test_policy_allows_exactly_the_scripts_on_the_page(self):
        scripts = re.findall(r"<script>(.*?)</script>", view.render(self.repo), re.DOTALL)
        hashes = {base64.b64encode(hashlib.sha256(s.encode()).digest()).decode() for s in scripts}
        self.assertEqual(hashes, set(re.findall(r"'sha256-([^']+)'", view.CONTENT_SECURITY_POLICY)))

    def test_http_route_is_loopback_read_only(self):
        with gateway.DynamicReportServer(
            ("127.0.0.1", 0), gateway.Handler, repo_root=self.repo,
            upstream="http://127.0.0.1:1", write_enabled=True,
        ) as server, mock.patch.object(gateway.Handler, "log_message"):
            worker = threading.Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                def request(method, host="localhost"):
                    with self.subTest(method=method, host=host):
                        conn = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=5)
                        try:
                            conn.request(method, view.ONBOARDING_PATH, headers={"Host": host})
                            response = conn.getresponse()
                            return response.status, dict(response.getheaders()), response.read()
                        finally:
                            conn.close()

                status, headers, body = request("GET")
                self.assertEqual(status, 200)
                self.assertIn(b"AI Portal Onboarding", body)
                self.assertEqual(headers["Cache-Control"], "no-store")
                self.assertIn("form-action 'none'", headers["Content-Security-Policy"])
                self.assertEqual(request("HEAD")[2], b"")
                self.assertEqual(request("POST")[0], 404)
                self.assertEqual(request("GET", host="public.example")[0], 404)
            finally:
                server.shutdown()
                worker.join(timeout=5)

    def test_local_navigation_link_is_opt_in_and_not_a_report_export(self):
        html = "<html><body>Report</body></html>"
        self.assertNotIn(view.ONBOARDING_PATH, gateway.inject_nav(html))
        self.assertIn(view.ONBOARDING_PATH, gateway.inject_nav(html, show_onboarding=True))
        self.assertIsNone(gateway.report_name_for_path(view.ONBOARDING_PATH))
        self.assertFalse(gateway.local_onboarding_request("0.0.0.0", "127.0.0.1", ["localhost"]))
        self.assertFalse(gateway.local_onboarding_request("127.0.0.1", "192.0.2.1", ["localhost"]))
        self.assertFalse(gateway.local_onboarding_request("127.0.0.1", "127.0.0.1", ["localhost", "localhost"]))


if __name__ == "__main__":
    unittest.main()
