"""The staff door itself: sign in, then ask for a pay slip.

  GET  /           hello, or who you are and which slip you want
  GET  /sign-in    sends the browser to the sign-in service (Entra or practice)
  GET  /answer     the browser comes back; the note is fetched and checked
  GET  /slip       one pay slip, if our PEOPLE table says so
  POST /sign-out   forgets you here

The door never sees a password. Who is asking comes only from the checked note.
"""

from __future__ import annotations

import base64
import hashlib
import html
import secrets
import time
from urllib.parse import urlencode, urlsplit

import jwt
import requests
from flask import Flask, abort, redirect, request, session

from . import note
from .pages import page
from .slips import Slips

SIGN_IN_S = 600         # how long a started sign-in may take
TIMEOUT = 15


class SignInService:
    """Where to send people, and whose signature to believe. Read from the service itself."""

    def __init__(self, door: note.Door, *, practice: bool) -> None:
        self.door, self.practice = door, practice
        self.http = requests.Session()
        if practice:
            self.http.trust_env = False     # on this machine: never through a proxy
        self._doc: dict | None = None
        self._keys: jwt.PyJWKSet | None = None

    def _get(self, url: str) -> dict:
        r = self.http.get(url, timeout=TIMEOUT)
        r.raise_for_status()
        return r.json()

    def doc(self) -> dict:
        if self._doc is None:
            doc = self._get(f"{self.door.issuer}/.well-known/openid-configuration")
            if doc.get("issuer") != self.door.issuer:
                raise note.Refused("the sign-in service gave another name than the one we asked")
            self._doc = doc
        return self._doc

    def keys(self, kid: str | None) -> jwt.PyJWKSet:
        """The service changes its keys now and then, so look again once for one we do not know."""
        if self._keys is None or all(k.key_id != kid for k in self._keys.keys):
            self._keys = jwt.PyJWKSet.from_dict(self._get(self.doc()["jwks_uri"]))
        return self._keys

    def fetch_note(self, code: str, verifier: str, answer_url: str) -> str:
        r = self.http.post(self.doc()["token_endpoint"], timeout=TIMEOUT, data={
            "grant_type": "authorization_code", "client_id": self.door.client, "code": code,
            "redirect_uri": answer_url, "code_verifier": verifier, "scope": "openid profile"})
        token = r.json().get("id_token") if r.ok else None
        if not token:
            raise note.Refused("the sign-in service did not give us a note")
        return token

    def check(self, token: str, nonce: str) -> note.Visitor:
        try:
            kid = jwt.get_unverified_header(token).get("kid")
        except jwt.PyJWTError:
            raise note.Refused("that is not a note at all") from None
        return note.check(token, self.keys(kid), self.door, nonce)


def create_app(service: SignInService, badges: dict[str, str], slips: Slips, base: str) -> Flask:
    base = base.rstrip("/")
    answer_url = base + "/answer"
    app = Flask(__name__)
    app.secret_key = secrets.token_bytes(32)        # new each start, so a restart signs everybody out
    app.config.update(SESSION_COOKIE_NAME="staff_door", SESSION_COOKIE_HTTPONLY=True, SESSION_COOKIE_SAMESITE="Lax")
    started: dict[str, dict] = {}                   # sign-ins under way; each is used once
    people, payruns = slips.lists()
    names = dict(people)
    e = html.escape

    def show(title: str, body: str, status: int = 200):
        return page(title, body, practice=service.practice), status

    def turned_away(why: str):
        return show("Not signed in", f"""<p class="kind">Oregon Rain Forest staff door</p><h1>You are not signed in</h1>
<div class="answer no" id="answer"><p><b>Refused:</b> <span id="why">{e(why)}</span>.</p></div>
<p>Nothing was opened.</p><p><a class="go" href="/sign-in">Try again</a></p>""", 401)

    def who() -> tuple[str, str] | None:
        """(person in our table, name to greet), read again from our own list at every request."""
        if session.get("until", 0) <= time.time():
            return None
        person = badges.get(session.get("badge", ""))
        return (person, session["name"]) if person in names else None

    @app.before_request
    def this_machine_only():
        if (urlsplit("//" + request.host).hostname or "") not in ("localhost", "127.0.0.1"):
            abort(400, "the staff door answers on this machine only")

    @app.after_request
    def private(resp):
        resp.headers["Cache-Control"] = "no-store"
        resp.headers["Referrer-Policy"] = "no-referrer"
        resp.headers["Content-Security-Policy"] = "default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'"
        return resp

    def head(person: str, name: str) -> str:
        job = slips.job(person) or ""
        return f"""<div class="bar"><p class="kind">Oregon Rain Forest staff door</p>
<form method="post" action="/sign-out"><button class="quiet">Sign out</button></form></div>
<h1>Hello, <span id="name">{e(name)}</span></h1>
<p>Your badge belongs to <b id="person">{e(person)}</b>, {e(job[:1].lower() + job[1:])}.</p>"""

    def ask_form(person: str, payrun: str) -> str:
        def options(rows, chosen):
            return "".join(f'<option value="{e(v)}"{" selected" if v == chosen else ""}>{e(t)}</option>' for v, t in rows)
        return f"""<form class="ask" action="/slip"><label>Whose pay slip?<br><select name="person">
{options([(p, f"{p}  {n}") for p, n in people], person)}</select></label>
<label>Pay run<br><select name="payrun">{options([(p, p) for p in payruns], payrun)}</select></label><button>Open it</button></form>"""

    @app.get("/")
    def front():
        me = who()
        if me:
            return show("Staff door", head(*me) + ask_form(me[0], "2025-07A"))
        return show("Staff door", f"""<p class="kind">Oregon Rain Forest LLC, a made-up boat builder</p><h1>Staff door</h1>
<p>Pay slips are private. {"The practice service" if service.practice else "Microsoft"} says who you are, and our own
table of people says what you may open. We never see your password.</p>
<p><a class="go" href="/sign-in">Sign in{"" if service.practice else " with Microsoft"}</a></p>""")

    @app.get("/sign-in")
    def sign_in():
        now = time.time()
        for old in [s for s, v in started.items() if v["until"] < now]:
            del started[old]
        session.clear()
        state, nonce, verifier = (secrets.token_urlsafe(32) for _ in range(3))
        started[state] = {"nonce": nonce, "verifier": verifier, "until": now + SIGN_IN_S}
        session["state"] = state
        ask = {"client_id": service.door.client, "response_type": "code", "redirect_uri": answer_url,
               "response_mode": "query", "scope": "openid profile", "state": state, "nonce": nonce,
               "prompt": "select_account", "code_challenge_method": "S256",
               "code_challenge": base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()}
        try:
            return redirect(service.doc()["authorization_endpoint"] + "?" + urlencode(ask))
        except (requests.RequestException, note.Refused):
            return turned_away("the sign-in service does not answer")

    @app.get("/answer")
    def answer():
        state = session.pop("state", None)
        begun = started.pop(state, None) if state else None
        if not begun or request.args.get("state") != state or begun["until"] < time.time():
            return turned_away("this answer does not belong to a sign-in you started here")
        if "code" not in request.args:
            return turned_away("the sign-in service said no (cancelled, or the account is switched off)")
        try:
            visitor = service.check(service.fetch_note(request.args["code"], begun["verifier"], answer_url), begun["nonce"])
        except note.Refused as no:
            return turned_away(str(no))
        except requests.RequestException:
            return turned_away("the sign-in service does not answer")
        if badges.get(visitor.badge) not in names:
            return show("No badge", f"""<p class="kind">Oregon Rain Forest staff door</p><h1>We know who you are, but you have no badge here</h1>
<div class="answer no" id="answer"><p><b>Refused:</b> <span id="why">{e(visitor.name)} is signed in, but is not in our table of people</span>.</p></div>
<p><a class="go" href="/sign-in">Sign in as somebody else</a></p>""", 403)
        session.update(badge=visitor.badge, name=visitor.name, until=visitor.until)
        return redirect(base + "/")

    @app.get("/slip")
    def slip():
        me = who()
        if not me:
            return redirect(base + "/")
        person, payrun = request.args.get("person", ""), request.args.get("payrun", "")
        if person not in names or payrun not in payruns:
            abort(404, "no such person or pay run")
        status, text = slips.ask(me[0], person, payrun)
        if status == 200:
            why = "it is your own" if person == me[0] else "your job sees all pay"
            result = f'<div class="answer" id="answer"><p><b>Opened:</b> <span id="why">{why}</span>.</p></div><pre id="slip">{e(text)}</pre>'
        else:
            result = f'<div class="answer no" id="answer"><p><b>{"Refused" if status == 403 else "Nothing here"}:</b> <span id="why">{e(text)}</span></p></div>'
            if status == 403:
                result += f"<p>You are properly signed in. That proves who you are. It does not make {e(names[person])}'s pay your business.</p>"
        return show("Pay slip", head(*me) + ask_form(person, payrun) + result, status)

    @app.post("/sign-out")
    def sign_out():
        session.clear()
        return redirect(base + "/")

    return app
