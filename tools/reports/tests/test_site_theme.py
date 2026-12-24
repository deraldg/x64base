"""Every local /AI page follows one theme: the website's tokens, readable in both modes."""

import re
import sys
import unittest
from pathlib import Path


REPORTS = Path(__file__).resolve().parents[1]
if str(REPORTS) not in sys.path:
    sys.path.insert(0, str(REPORTS))
import serve_dynamic_reports as gateway
import site_theme

# build_reports.py and PROCESS_DIAGRAMS.html name the same tokens differently.
NAMES = {"bg": "bg", "card": "panel", "border": "line", "fg": "tx", "muted": "dim",
         "brand": "acc", "green": "ok", "orange": "warn", "red": "bad"}
COPIES = ("build_reports.py", "static/PROCESS_DIAGRAMS.html")
LITERAL = re.compile(r"#[0-9a-fA-F]{3,8}\b|rgba?\(")


def palette(text: str, selector: str) -> dict[str, str]:
    body = re.search(re.escape(selector) + r"\s*\{(.*?)\}", text, re.DOTALL).group(1)
    return dict(re.findall(r"--([\w-]+):\s*(#[0-9a-f]{6})", body))


def both(text: str) -> dict[str, dict[str, str]]:
    light = palette(text, ":root")
    return {"light": light, "dark": {**light, **palette(text, "html.dark")}}


def contrast(first: str, second: str) -> float:
    def luminance(value):
        channels = [int(value[i:i + 2], 16) / 255 for i in (1, 3, 5)]
        channels = [c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
        return sum(w * c for w, c in zip((0.2126, 0.7152, 0.0722), channels))

    low, high = sorted((luminance(first), luminance(second)))
    return (high + 0.05) / (low + 0.05)


class SiteThemeTests(unittest.TestCase):
    def assert_readable(self, themes, pairs):
        for name, theme in themes.items():
            for fg, bg in pairs:
                with self.subTest(theme=name, fg=fg, bg=bg):
                    self.assertGreaterEqual(contrast(theme[fg], theme[bg]), 4.5)

    def test_copies_match_the_shared_palette(self):
        shared = both(site_theme.PALETTE)
        for path in COPIES:
            text = (REPORTS / path).read_text(encoding="utf-8")
            copy = both(text)
            for theme, tokens in shared.items():
                for name, value in tokens.items():
                    with self.subTest(path=path, theme=theme, token=name):
                        self.assertEqual(copy[theme][NAMES[name]], value)

    def test_text_is_readable_in_both_themes(self):
        self.assert_readable(both(site_theme.PALETTE), [
            (fg, bg) for fg in ("fg", "muted", "brand", "green", "orange", "red")
            for bg in ("bg", "card")])
        reports = (REPORTS / "build_reports.py").read_text(encoding="utf-8")
        self.assert_readable(both(reports), [
            (fg, bg) for fg in ("tx", "dim", "acc", "ok", "warn", "bad")
            for bg in ("bg", "panel", "pillbg", "notebg")] + [("privtx", "privbg"), ("inttx", "intbg")])

    def test_rules_use_variables_only(self):
        known = set(palette(site_theme.PALETTE, ":root"))
        for css in (site_theme.PAGE_CSS, site_theme.TOGGLE_CSS, gateway.NAV_CSS):
            self.assertEqual(LITERAL.findall(css), [])
            self.assertLessEqual(set(re.findall(r"var\(--([\w-]+)\)", css)), known)

    def test_gateway_pages_carry_the_theme_and_the_button(self):
        name = next(iter(gateway.WEEKLY_PAGES))
        report = b'<html><head></head><body><div class="wrap"></div></body></html>'
        pages = {
            "live": gateway.decorate_live_html(report, "now"),
            "weekly": gateway.decorate_weekly_html(report, "2026-12-21"),
            "not built": gateway.weekly_not_built_html(name),
        }
        for label, body in pages.items():
            with self.subTest(page=label):
                text = body.decode("utf-8")
                self.assertEqual(text.count(site_theme.TOGGLE_BUTTON), 1)
                self.assertIn(site_theme.TOGGLE_SCRIPT, text)
                self.assertNotRegex(text, r'style="[^"]*#[0-9a-f]{3}')

    def test_small_pages_set_the_theme_before_the_stylesheet(self):
        text = site_theme.page("A <title>", "<p>Body</p>")
        self.assertIn("<title>A &lt;title&gt;</title>", text)
        self.assertLess(text.index("localStorage.getItem('theme')"), text.index("<style>"))


if __name__ == "__main__":
    unittest.main()
