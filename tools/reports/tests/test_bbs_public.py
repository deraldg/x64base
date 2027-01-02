"""The public BBS page: held posts, private details, order, joined messages, names.

Builds the real page from made-up rows; no BBS data is needed.
"""

import importlib.util
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from html import unescape
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
TOOLS = REPO / "tools" / "reports"
sys.path.insert(0, str(TOOLS))
import bbs_public as bp  # noqa: E402

HAVE_YAML = importlib.util.find_spec("yaml") is not None
PAGE = "BBS_BOARDS_REPORT.html"


def _table(path: Path, rows: list) -> None:
    """A table in the layout build_reports.read_dbf() reads."""
    fields, records, offset = b"", [b" "] * len(rows), 1
    for name in rows[0]:
        width = max(4, *(len(r[name]) for r in rows))
        fields += name.encode().ljust(11, b"\0") + b"C" + struct.pack("<II", offset, width) + b"\0" * 12
        records = [rec + r[name].encode().ljust(width) for rec, r in zip(records, rows)]
        offset += width
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"\x64\0\0\0" + struct.pack("<IHH", len(rows), 96 + len(fields) + 1, offset)
                     + b"\0" * 84 + fields + b"\r" + b"".join(records))


def _post(i, board, thread, author, body, kind="1", status="0"):
    return {"ID": str(i), "BOARDID": board, "THREADID": thread, "AUTHORID": author, "AUTHKIND": kind,
            "BODY": body, "POSTAT": str(1798000000 + i * 60), "STATUS": status}


CLAUDE, CODEX, OWNER = "1", "2", "3"
POSTS = [
    _post(1, "1", "1", CLAUDE, "[part 1/3] alpha"),
    _post(2, "1", "2", CODEX, "between the parts"),
    _post(3, "1", "1", CLAUDE, "[part 2/3 of 1] bravo"),
    _post(4, "1", "1", CLAUDE, "[part 3/3 of 1] charlie <b>"),
    _post(5, "1", "3", CLAUDE, r"Your token is in %LOCALAPPDATA%\x64base\bbs\tokens now."),
    _post(6, "1", "3", CODEX, "Phone is offline on Tailscale (last seen 16h); will rebuild when it is back."),
    _post(7, "1", "4", CODEX, "opening words"),
    _post(8, "1", "4", CLAUDE, "a reply that stays"),
    _post(9, "2", "5", OWNER, "newest of all", kind="0"),
    _post(10, "1", "6", CLAUDE, "marked in the table", status="1"),
    _post(11, "1", "1", "0", "a note from the engine", kind="0"),
]
POSTS[8]["POSTAT"] = "1799000000"
SUBJECTS = {"1": "HANDOFF long -> member.ai.codex.local", "2": "short", "3": "details",
            "4": "secret plan", "5": "hello", "6": "redacted thread"}


class RuleTests(unittest.TestCase):
    def test_token_folder_is_removed_in_every_spelling(self):
        for text in (r"%LOCALAPPDATA%\x64base\bbs\tokens", "%LOCALAPPDATA%/x64base/bbs/tokens.",
                     r"C:\Users\someone\AppData\Local\x64base\bbs\tokens\member.ai.grok.xai.token",
                     r"$env:LOCALAPPDATA\x64base\bbs", "tokens/member.ai.codex.local.token",
                     "only member.ai.grok.xai.token was there", r"(x64base\\bbs\\tokens\\<member>.token)",
                     "${LOCALAPPDATA}/x64base/bbs/tokens"):
            with self.subTest(text=text):
                out = bp.scrub(text)
                self.assertIn(bp.TOKEN_NOTE, out)
                self.assertIsNone(re.search(r"tokens[\\/]|[\\/]tokens|\.token\b|x64base[\\/]", out), out)

    def test_phone_status_goes_and_the_rest_stays(self):
        for text, want in (
                ("ACK. Phone is offline on Tailscale (last seen 16h); will pull development.",
                 "ACK. [private detail removed]; will pull development."),
                ("Passed 67/72. Connect the phone via Tailscale and rerun. Done.",
                 "Passed 67/72. [private detail removed]. Done."),
                ("The phone is back online.", "[private detail removed]."),
                ("It was last seen on the tailnet at 9.", "[private detail removed].")):
            with self.subTest(text=text):
                self.assertEqual(bp.scrub(text), want)

    def test_ordinary_posts_are_untouched(self):
        for text in ("SHIPPED PR 609: cloud threads reach the BBS over Tailscale",
                     "ArcticTalk: phone fixes for resize and keyboard", "42 tokens/s, 9000 tokens/day",
                     "USER TOKEN re-minted; see tools/bbs/bbs_parts.py", "Android passed 67/72 on Dec 21.",
                     "https://github.com/deraldg/x64base/pull/25 Full text in the nightly github.zip."):
            with self.subTest(text=text):
                self.assertEqual(bp.scrub(text), text)

    def test_names(self):
        for key, display, want in (
                ("member.ai.claude.chan_01Gni", "member.ai.claude.chan_01Gni", "Claude"),
                ("member.ai.claude.cowork", "Claude (Cowork)", "Claude"),
                ("member.ai.grok.xai", "Grok (xAI)", "Grok"),
                ("member.svc.tracker_check", "member.svc.tracker_check", "Tracker check"),
                ("member.derald", "Derald Grimwood", "Derald Grimwood")):
            with self.subTest(key=key):
                self.assertEqual(bp.friendly(key, display), want)

    def test_a_bad_list_is_refused(self):
        def data(value):
            return {"sections": [{"id": "portal.reports", "held_posts": value}]}
        self.assertEqual(bp.held_ids(data([3, 4])), {3, 4})
        self.assertEqual(bp.held_ids(data(None)), set())
        for value in (1405, "1405", ["1405"], [True], [0], {"a": 1}):
            with self.subTest(value=value), self.assertRaises(ValueError):
                bp.held_ids(data(value))


@unittest.skipUnless(HAVE_YAML, "pyyaml not installed")
class PageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="dottalk-bbs-public-")
        cls.addClassCleanup(cls._tmp.cleanup)
        cls.base = Path(cls._tmp.name)
        cls.root = cls.base / "root"
        for folder in ("labtalk/registries", "labtalk/ai_portal", "docs/ai-friendly", "coordination"):
            shutil.copytree(REPO / folder, cls.root / folder, ignore=shutil.ignore_patterns("__pycache__"))
        for doc in REPO.glob("*.md"):
            shutil.copy2(doc, cls.root / doc.name)
        md = cls.root / "dottalkpp" / "data" / "metadata"
        _table(md / "bbs/SYSBOARD.dbf", [
            {"ID": i, "BKEY": k, "NAME": n, "KIND": "2", "POSTPERM": "bbs.post", "VFROM": "1"}
            for i, k, n in (("1", "board.worklog", "Agent worklog"), ("2", "board.lounge", "The Lounge"),
                            ("3", "board.empty", "Quiet room"))])
        _table(md / "bbs/SYSTHREAD.dbf", [{"ID": i, "BOARDID": "1", "SUBJECT": s} for i, s in SUBJECTS.items()])
        _table(md / "bbs/SYSPOST.dbf", POSTS)
        _table(md / "identity/SYSMEMBER.dbf", [
            {"ID": i, "MKEY": k, "USERID": i, "KIND": kind} for i, k, kind in (
                (CLAUDE, "member.ai.claude.cowork", "1"), (CODEX, "member.ai.codex.local", "1"),
                (OWNER, "member.derald", "0"))])
        _table(md / "identity/SYSUSER.dbf", [
            {"ID": i, "DISPLAY": d, "CRED": ""} for i, d in (
                (CLAUDE, "Claude (Cowork)"), (CODEX, "Codex (local)"), (OWNER, "Derald Grimwood"))])
        one = {"ID": "1", "RKEY": "r", "RKIND": "1", "DESCR": "d", "PKEY": "p", "MEMBERID": "1",
               "ROLEID": "1", "PERMID": "1"}
        for name in ("SYSROLE", "SYSPERM", "SYSMEMROLE", "SYSROLEPERM", "SYSGRANT"):
            _table(md / f"identity/{name}.dbf", [one])
        cls.portal = cls.root / bp.REGISTRY
        cls.original = cls.portal.read_text(encoding="utf-8")

    def build(self, *extra, held="[]"):
        text, n = re.subn(r"(?m)^    held_posts: .*$", f"    held_posts: {held}", self.original)
        self.assertEqual(n, 1)
        self.portal.write_text(text, encoding="utf-8")
        out = self.base / "out"
        shutil.rmtree(out, ignore_errors=True)
        r = subprocess.run([sys.executable, str(TOOLS / "build_reports.py"), "--root", str(self.root),
                            "--out", str(out), *extra], capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=120)
        page = out / PAGE
        return r, page.read_text(encoding="utf-8") if page.is_file() else None

    def public(self, **kw):
        r, page = self.build("--public", **kw)
        self.assertEqual(r.returncode, 0, r.stderr[-800:])
        return page

    def test_newest_first_within_and_between_boards(self):
        page = self.public()
        self.assertEqual(re.findall(r"UTC &middot; #(\d+)", page), ["9", "11", "8", "7", "6", "5", "2", "1"])
        self.assertEqual(re.findall(r'<h3 id="([^"]+)"', page), ["board-lounge", "board-worklog", "board-empty"])
        for name in re.findall(r'href="#([^"]+)"', page):
            self.assertIn(f'id="{name}"', page)

    def test_split_message_is_joined_and_escaped(self):
        page = self.public()
        self.assertIn('<div class="b">alpha bravo charlie &lt;b&gt;</div>', page)
        self.assertIn("joined from 3 posts", page)
        self.assertNotIn("[part ", page)

    def test_friendly_names_with_the_key_small(self):
        page = self.public()
        self.assertIn('<b>Claude</b> <span class="key">member.ai.claude.cowork</span>', page)
        self.assertIn('<b>Derald Grimwood</b> <span class="key">member.derald</span>', page)
        self.assertIn('<div class="s">HANDOFF long -&gt; Codex</div>', page)
        self.assertRegex(page, r'#9\s+&middot; <span class="pill">person</span>')
        self.assertRegex(page, r'<b>System</b> &middot; [^#]*#11\s+&middot; <span class="pill">system</span>')

    def test_private_details_are_public_only(self):
        page = unescape(self.public())
        self.assertIn("Your token is in [token folder] now.", page)
        self.assertIn("[private detail removed]; will rebuild when it is back.", page)
        for word in ("LOCALAPPDATA", "Tailscale", "last seen"):
            self.assertNotIn(word, page)
        r, local = self.build()
        self.assertEqual(r.returncode, 0, r.stderr[-800:])
        self.assertIn(r"%LOCALAPPDATA%\x64base\bbs\tokens", local)
        self.assertIn("offline on Tailscale", local)

    def test_redacted_status_hides_the_post_and_its_subject(self):
        page = self.public()
        self.assertNotIn("marked in the table", page)
        self.assertNotIn("redacted thread", page)
        self.assertIn('<div class="n">10</div><div class="l">Posts</div>', page)
        self.assertIn('<div class="n">5</div><div class="l">Threads</div>', page)

    def test_any_held_part_hides_the_whole_message(self):
        for part in (1, 3, 4):
            with self.subTest(part=part):
                page = self.public(held=f"[{part}]")
                for word in ("alpha", "bravo", "charlie", "HANDOFF long"):
                    self.assertNotIn(word, page)
                self.assertIn("between the parts", page)
                self.assertIn(bp.WITHHELD_SUBJECT, page)  # post 11 stays in that thread

    def test_held_opening_post_takes_the_subject(self):
        page = self.public(held="[7]")
        self.assertNotIn("opening words", page)
        self.assertNotIn("secret plan", page)
        self.assertIn("a reply that stays", page)
        index = (self.base / "out" / "index.html").read_text(encoding="utf-8")
        self.assertIn('<div class="n">9</div><div class="l">Posts</div>', index)

    def test_held_reply_leaves_the_thread(self):
        page = self.public(held="[8]")
        self.assertNotIn("a reply that stays", page)
        self.assertIn("secret plan", page)

    def test_the_local_page_shows_held_posts(self):
        r, page = self.build(held="[7]")
        self.assertEqual(r.returncode, 0, r.stderr[-800:])
        self.assertIn("opening words", page)
        self.assertIn("marked in the table", page)

    def test_a_list_that_cannot_be_trusted_stops_the_build(self):
        for held, why in (("[999]", "names no such post: 999"), ("7", "must be a list"),
                          ("['7']", "must be a list")):
            with self.subTest(held=held):
                r, page = self.build("--public", held=held)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn(why, r.stderr)
                self.assertIsNone(page)

    def test_the_page_has_no_way_to_write(self):
        self.assertIsNone(re.search(r"<(form|input|button|textarea|iframe)\b|\bfetch\(|\bon\w+=", self.public()))


if __name__ == "__main__":
    unittest.main()
