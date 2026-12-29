"""Tests of the staff door (AIF-216). No network, no Microsoft account.

    python labtalk/staff_door/tests/test_staff_door.py -v

Both web servers really run, on free ports of this machine, and a small browser made of
`requests` walks through them. The year of data is generated fresh into a temporary folder.
"""

from __future__ import annotations

import html
import logging
import re
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "src"))

try:
    import jwt
    import requests
    from flask import Flask
    from flask.sessions import SecureCookieSessionInterface
    from werkzeug.serving import make_server

    from labtalk.staff_door import app as door_app
    from labtalk.staff_door import cli, note, practice, settings
    from labtalk.staff_door.slips import SCRIPTS, Slips
except ImportError as e:  # packages from src/labtalk/staff_door/requirements.txt missing
    raise unittest.SkipTest(f"staff door requirements not installed: {e}")

TENANT, CLIENT, PERSON = (f"{n * 8}-{n * 4}-4{n * 3}-8{n * 3}-{n * 12}" for n in "123")
RUN = "2025-07A"


def setUpModule():
    logging.getLogger("werkzeug").setLevel(logging.ERROR)      # no line for each request
    global TMP, DB
    TMP = tempfile.TemporaryDirectory()
    subprocess.run([sys.executable, "-I", str(SCRIPTS / "generate_orf.py"), "--out", TMP.name], check=True, capture_output=True)
    DB = Path(TMP.name) / "sqlite" / "s4style_erp.sqlite"


def tearDownModule():
    TMP.cleanup()


class Notes(unittest.TestCase):
    """Every check refuses what it is for, and lets it through when it is switched off."""

    @classmethod
    def setUpClass(cls):
        cls.service = practice.Service("http://localhost:1")
        cls.keys = jwt.PyJWKSet.from_dict(cls.service.jwks())

    def read(self, token, nonce="N"):
        return note.check(token, self.keys, self.service.door(), nonce)

    def refused(self, token, words, nonce="N"):
        with self.assertRaises(note.Refused) as no:
            self.read(token, nonce)
        self.assertIn(words, str(no.exception))

    def test_good_note(self):
        self.assertEqual(practice.BADGES[self.read(self.service.note("noor", "N")).badge], "P09")

    def test_each_check_is_needed(self):
        for check, token, nonce, words in [
            ("audience", self.service.note("noor", "N", "other_app"), "N", "different app"),
            ("issuer", self.service.note("noor", "N", "other_company"), "N", "another directory"),
            ("time", self.service.note("noor", "N", "expired"), "N", "out of date"),
            ("nonce", self.service.note("noor", "N"), "M", "another sign-in"),
            ("person", self.service.note("noor", "N", oid=""), "N", "who it is about"),
        ]:
            with self.subTest(check):
                self.refused(token, words, nonce)
                with mock.patch.dict(note.CHECKS):
                    del note.CHECKS[check]
                    self.read(token, nonce)         # believed: so that check, and no other, said no

    def test_signature_is_needed(self):
        real = jwt.decode

        def blind(token, _key, **kw):
            return real(token, options={**kw["options"], "verify_signature": False})
        for kind in ("changed", "forged"):
            with self.subTest(kind):
                token = self.service.note("noor", "N", kind)
                self.refused(token, "signature does not fit")
                with mock.patch.object(note.jwt, "decode", blind):
                    self.assertEqual(practice.BADGES[self.read(token).badge], "P02")    # Noor becomes the controller

    def test_unsigned_and_swapped_algorithms(self):
        claims = jwt.decode(self.service.note("tobias", "N"), options={"verify_signature": False})
        self.refused(jwt.encode(claims, None, algorithm="none", headers={"kid": practice.KID}), "signature")
        self.refused(jwt.encode(claims, "s" * 32, algorithm="HS256", headers={"kid": practice.KID}), "signature")
        self.refused(jwt.encode(claims, self.service.key, algorithm="RS256", headers={"kid": "unknown"}), "do not know")

    def test_not_yet_valid_and_right_issuer_wrong_tenant(self):
        self.refused(self.service.note("noor", "N", nbf=int(time.time()) + 3600), "out of date")
        self.refused(self.service.note("noor", "N", tid=practice.OTHER_TENANT), "another directory")

    def test_name_and_email_do_not_decide(self):
        v = self.read(self.service.note("noor", "N", name="Tobias Dunlark", preferred_username="tobias@practice.example"))
        self.assertEqual(practice.BADGES[v.badge], "P09")


class Walk(unittest.TestCase):
    """A browser walks up to the door."""

    @classmethod
    def setUpClass(cls):
        def start(make):
            srv = make_server("127.0.0.1", 0, make, threaded=True)
            threading.Thread(target=srv.serve_forever, daemon=True).start()
            return srv
        hold = lambda env, start_response: cls.apps[env["SERVER_PORT"]](env, start_response)  # noqa: E731
        cls.apps = {}
        a, b = start(hold), start(hold)
        cls.servers = (a, b)
        cls.slips = Slips(DB)
        door, pretend, cls.service = cli.practice_door(cls.slips, a.port, b.port, name=cli.HOST)   # by number, see practice_door
        cls.apps.update({str(a.port): door, str(b.port): pretend})
        cls.base, cls.port = f"http://{cli.HOST}:{a.port}", a.port

    @classmethod
    def tearDownClass(cls):
        for s in cls.servers:
            s.shutdown()
            s.server_close()

    def browser(self):
        b = requests.Session()
        b.trust_env = False
        self.addCleanup(b.close)
        return b

    def sign_in(self, b, who, kind="good"):
        form = b.get(self.base + "/sign-in")
        self.assertIn("This is not Microsoft", form.text)
        hidden = dict(re.findall(r'type="hidden" name="(\w+)" value="([^"]*)"', form.text))
        return b.post(form.url.split("?")[0], data={**hidden, "who": who, "kind": kind})

    def slip(self, b, person="P09", **more):
        return b.get(self.base + "/slip", params={"person": person, "payrun": RUN, **more})

    def test_same_answers_as_todays_viewer(self):
        for who, asker, opens in (("noor", "P09", True), ("greta", "P07", False), ("tobias", "P02", True)):
            with self.subTest(who):
                old = subprocess.run([sys.executable, "-I", str(SCRIPTS / "orf_payslip.py"), "--db", str(DB), "slip", "P09", RUN, "--as", asker],
                                     capture_output=True, text=True, encoding="utf-8")
                b = self.browser()
                self.assertIn(f'<b id="person">{asker}</b>', self.sign_in(b, who).text)
                r = self.slip(b)
                self.assertEqual((old.returncode == 0, r.status_code), (opens, 200 if opens else 403))
                if opens:
                    self.assertIn(old.stdout.strip(), html.unescape(r.text))
                else:
                    self.assertIn(old.stderr.strip().removeprefix("STOP: "), html.unescape(r.text))
                    self.assertNotIn("Money to the bank", r.text)

    def test_typing_another_name_does_nothing(self):
        b = self.browser()
        self.sign_in(b, "greta")
        for trick in ({"as": "P02"}, {"asker": "P02"}, {"badge": "P02"}):
            self.assertEqual(self.slip(b, **trick).status_code, 403)

    def test_bad_notes_open_nothing(self):
        for kind in set(practice.NOTES) - {"good"}:
            with self.subTest(kind):
                b = self.browser()
                self.assertEqual(self.sign_in(b, "greta", kind).status_code, 401)
                self.assertNotIn("Money to the bank", self.slip(b).text)

    def test_leaver_and_stranger(self):
        r = self.sign_in(self.browser(), "emeric")
        self.assertEqual(r.status_code, 401)
        self.assertIn("switched off", r.text)
        b = self.browser()
        r = self.sign_in(b, "visitor")
        self.assertEqual(r.status_code, 403)
        self.assertIn("not in our table", r.text)
        self.assertNotIn("Money to the bank", self.slip(b).text)

    def test_not_signed_in(self):
        self.assertIn("Sign in", self.slip(self.browser()).text)

    def test_answer_for_somebody_else_is_refused(self):
        """An attacker's finished sign-in, put into the victim's browser."""
        thief, victim = self.browser(), self.browser()
        form = thief.get(self.base + "/sign-in")
        hidden = dict(re.findall(r'type="hidden" name="(\w+)" value="([^"]*)"', form.text))
        back = thief.post(form.url.split("?")[0], data={**hidden, "who": "greta", "kind": "good"}, allow_redirects=False).headers["Location"]
        victim.get(self.base + "/sign-in")
        self.assertEqual(victim.get(back).status_code, 401)
        self.assertEqual(thief.get(back).status_code, 200)
        self.assertEqual(thief.get(back).status_code, 401)      # and it is good only once

    def test_code_needs_its_other_half(self):
        self.service.codes["C"] = {"code_challenge": "x", "until": time.time() + 60, "who": "noor", "nonce": "", "kind": "good"}
        r = self.browser().post(self.service.base + "/token", data={"code": "C", "code_verifier": "guess"})
        self.assertEqual(r.status_code, 400)

    def test_cookie_cannot_be_rewritten(self):
        mine = self.apps[str(self.port)]

        def ask_with(app):
            wanted = {"badge": f"{practice.TENANT}/{practice.oid('tobias')}", "name": "x", "until": time.time() + 60}
            cookie = SecureCookieSessionInterface().get_signing_serializer(app).dumps(wanted)
            return self.browser().get(self.base + "/slip", params={"person": "P09", "payrun": RUN}, headers={"Cookie": "staff_door=" + cookie}).text
        thief = Flask("thief")
        thief.secret_key = "a guess"
        self.assertNotIn("Money to the bank", ask_with(thief))
        self.assertIn("Money to the bank", ask_with(mine))      # so it is the signature that stopped the thief

    def test_session_ends_with_the_note(self):
        b = self.browser()
        self.sign_in(b, "noor")
        self.assertEqual(self.slip(b).status_code, 200)
        with mock.patch.object(door_app.time, "time", return_value=time.time() + practice.LIVES_S + 5):
            self.assertNotIn("Money to the bank", self.slip(b).text)

    def test_sign_out(self):
        b = self.browser()
        self.sign_in(b, "noor")
        b.post(self.base + "/sign-out")
        self.assertNotIn("Money to the bank", self.slip(b).text)

    def test_only_this_machine(self):
        r = self.browser().get(self.base + "/", headers={"Host": "staff.example"})
        self.assertEqual(r.status_code, 400)
        self.assertTrue(all(s.host == "127.0.0.1" for s in self.servers))
        self.assertEqual(cli.HOST, "127.0.0.1")

    def test_headers_and_unknown_people(self):
        b = self.browser()
        self.assertIn("no-store", self.sign_in(b, "tobias").headers["Cache-Control"])
        self.assertEqual(self.slip(b, "P99").status_code, 404)
        self.assertEqual(self.slip(b, "P12").status_code, 404)      # a real person, not paid in that run

    def test_only_one_door_at_a_time(self):
        with self.assertRaises(SystemExit) as stop:
            cli.need_free(self.port)
        self.assertIn("Only one door", str(stop.exception))


class RealDoor(unittest.TestCase):
    """What can be known about the real door without calling Microsoft."""

    def make(self, **cfg):
        return cli.real_door({"tenant": TENANT, "client": CLIENT, "badges": {PERSON: "P09"}, **cfg}, Slips(DB))

    def test_does_not_believe_the_practice_service(self):
        service = practice.Service("http://localhost:1")
        door = note.Door(issuer=f"{settings.ENTRA}{TENANT}/v2.0", tenant=TENANT, client=CLIENT)
        with self.assertRaises(note.Refused):
            note.check(service.note("tobias", "N"), jwt.PyJWKSet.from_dict(service.jwks()), door, "N")

    def test_any_microsoft_account_is_refused(self):
        for word in ("common", "organizations", "consumers"):
            with self.assertRaises(SystemExit):
                self.make(tenant=word)

    def test_no_practice_banner_and_not_set_up(self):
        r = self.make().test_client().get("/", base_url="http://localhost:5002")
        self.assertIn("Sign in with Microsoft", r.text)
        self.assertNotIn('id="practice"', r.text)
        with self.assertRaises(SystemExit):
            cli.real_door({}, Slips(DB))

    def test_what_is_sent_to_microsoft(self):
        doc = {"issuer": f"{settings.ENTRA}{TENANT}/v2.0", "authorization_endpoint": f"{settings.ENTRA}{TENANT}/oauth2/v2.0/authorize"}
        with mock.patch.object(door_app.SignInService, "_get", return_value=doc) as get:
            to = self.make().test_client().get("/sign-in", base_url="http://localhost:5002").headers["Location"]
        get.assert_called_once_with(f"{settings.ENTRA}{TENANT}/v2.0/.well-known/openid-configuration")
        self.assertTrue(to.startswith(doc["authorization_endpoint"] + "?"))
        for part in ("code_challenge_method=S256", "scope=openid+profile", "redirect_uri=http%3A%2F%2Flocalhost%3A5002%2Fanswer"):
            self.assertIn(part, to)

    def test_settings_live_outside_the_repository(self):
        with tempfile.TemporaryDirectory() as d, mock.patch.dict("os.environ", {"X64BASE_STAFF_DOOR_HOME": d}), mock.patch("builtins.print"):
            cli.main(["set-up", "--tenant", TENANT, "--client", CLIENT])
            cli.main(["--db", str(DB), "badge", "P09", PERSON])
            self.assertEqual(settings.load(), {"tenant": TENANT, "client": CLIENT, "badges": {PERSON: "P09"}})
            with self.assertRaises(SystemExit):
                cli.main(["--db", str(DB), "badge", "P99", PERSON])
            cli.main(["set-up", "--tenant", PERSON, "--client", CLIENT])
            self.assertEqual(settings.load()["badges"], {})         # another directory, so no old badges
        with mock.patch.dict("os.environ", clear=False) as env:
            env.pop("X64BASE_STAFF_DOOR_HOME", None)
            self.assertNotIn(REPO, settings.home().parents)

    def test_set_up_asks_for_the_ids(self):
        ids = [f"{n * 8}-{n * 4}-4{n * 3}-8{n * 3}-{n * 12}" for n in "4567"]
        with tempfile.TemporaryDirectory() as d, mock.patch.dict("os.environ", {"X64BASE_STAFF_DOOR_HOME": d}), mock.patch("builtins.print"):
            typed = [TENANT, "common", CLIENT, ids[0], ids[0], ids[1], ids[2], ids[3]]     # a typing mistake and a repeat
            with mock.patch("builtins.input", side_effect=typed):
                cli.main(["set-up"])
            want = {"tenant": TENANT, "client": CLIENT, "badges": dict(zip(ids, ("P09", "P07", "P02", "P14")))}
            self.assertEqual(settings.load(), want)
            with mock.patch("builtins.input", return_value=""):                            # Enter keeps everything
                cli.main(["set-up"])
            self.assertEqual(settings.load(), want)
            with mock.patch("builtins.input", side_effect=[PERSON, KeyboardInterrupt]), self.assertRaises(KeyboardInterrupt):
                cli.main(["set-up"])
            self.assertEqual(settings.load(), want)                 # stopped half way: nothing changed
            with mock.patch("sys.stderr"), self.assertRaises(SystemExit):
                cli.main(["set-up", "--tenant", TENANT])


if __name__ == "__main__":
    unittest.main()
