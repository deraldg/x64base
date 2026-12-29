"""A pretend sign-in service, so that nobody needs a Microsoft account to try the door.

It speaks the same protocol as Entra (OpenID Connect, authorization code, PKCE) and
signs with a key made fresh each time it starts. There are no passwords: you pick who
you are. It can also hand out bad notes on purpose, to watch the door refuse them.

It runs only on this machine, and the real door never trusts it: the real door takes
its keys and its directory ID from Microsoft's address, which is written in app.py.
"""

from __future__ import annotations

import base64
import hashlib
import html
import json
import secrets
import time
import uuid
from urllib.parse import urlencode

import jwt
from cryptography.hazmat.primitives.asymmetric import rsa
from flask import Flask, abort, jsonify, redirect, request

from .note import Door
from .pages import page

_SPACE = uuid.UUID("5a5a5a5a-0000-4000-8000-000000000216")
TENANT = str(uuid.uuid5(_SPACE, "practice directory"))
CLIENT = str(uuid.uuid5(_SPACE, "the staff door"))
OTHER_CLIENT = str(uuid.uuid5(_SPACE, "the lunch menu"))
OTHER_TENANT = str(uuid.uuid5(_SPACE, "another company"))
KID = "practice-key"
LIVES_S = 3600

# who: (name, person in our PEOPLE table or None, account switched on)
WHO = {
    "noor": ("Noor Tamsett", "P09", True),
    "greta": ("Greta Stonwick", "P07", True),
    "tobias": ("Tobias Dunlark", "P02", True),
    "emeric": ("Emeric Sallowfield", "P14", False),
    "visitor": ("Quill Avendale", None, True),
}
ABOUT = {"noor": "cuts metal and sews seats", "greta": "Noor's boss", "tobias": "controller",
         "emeric": "the season is over", "visitor": "in the directory, but does not work here"}
NOTES = {
    "good": "A good note",
    "changed": "Change it afterwards: put the controller's ID in it",
    "forged": "Sign it with my own key",
    "other_app": "Use a note made for another app",
    "other_company": "Use a note from another company's directory",
    "expired": "Use yesterday's note",
}


def oid(who: str) -> str:
    return str(uuid.uuid5(_SPACE, who))


BADGES = {f"{TENANT}/{oid(who)}": person for who, (_n, person, _on) in WHO.items() if person}


def b64(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


class Service:
    def __init__(self, base: str) -> None:
        self.base = base.rstrip("/")
        self.issuer = f"{self.base}/{TENANT}/v2.0"
        self.key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        self.codes: dict[str, dict] = {}

    def door(self) -> Door:
        return Door(issuer=self.issuer, tenant=TENANT, client=CLIENT)

    def jwks(self) -> dict:
        jwk = json.loads(jwt.algorithms.RSAAlgorithm.to_jwk(self.key.public_key()))
        return {"keys": [{**jwk, "kid": KID, "use": "sig", "alg": "RS256"}]}

    def note(self, who: str, nonce: str, kind: str = "good", **over) -> str:
        now = int(time.time())
        claims = {"iss": self.issuer, "tid": TENANT, "aud": CLIENT, "oid": oid(who), "sub": b64(who.encode()),
                  "name": WHO[who][0], "preferred_username": f"{who}@practice.example",
                  "nonce": nonce, "iat": now, "nbf": now, "exp": now + LIVES_S, "ver": "2.0"}
        key = self.key
        if kind == "other_app":
            claims["aud"] = OTHER_CLIENT
        elif kind == "other_company":
            claims.update(tid=OTHER_TENANT, iss=f"{self.base}/{OTHER_TENANT}/v2.0")
        elif kind == "expired":
            claims.update(iat=now - 90000, nbf=now - 90000, exp=now - 86400)
        elif kind == "forged":
            claims.update(oid=oid("tobias"), name=WHO["tobias"][0])
            key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        claims.update(over)
        token = jwt.encode(claims, key, algorithm="RS256", headers={"kid": KID})
        if kind == "changed":
            head, _body, sig = token.split(".")
            claims.update(oid=oid("tobias"), name=WHO["tobias"][0])
            token = ".".join([head, b64(json.dumps(claims).encode()), sig])
        return token


def create_practice(service: Service, answer_url: str) -> Flask:
    app = Flask(__name__)

    @app.get(f"/{TENANT}/v2.0/.well-known/openid-configuration")
    def discovery():
        return jsonify(issuer=service.issuer, authorization_endpoint=f"{service.base}/authorize",
                       token_endpoint=f"{service.base}/token", jwks_uri=f"{service.base}/keys")

    @app.get("/keys")
    def keys():
        return jsonify(service.jwks())

    def asked(form) -> dict:
        ask = {k: form.get(k, "") for k in ("client_id", "redirect_uri", "state", "nonce", "code_challenge")}
        if ask["client_id"] != CLIENT or ask["redirect_uri"] != answer_url or not ask["code_challenge"]:
            abort(400, "the practice service only knows the staff door")
        return ask

    @app.get("/authorize")
    def authorize():
        ask = asked(request.args)
        e = html.escape
        hidden = "".join(f'<input type="hidden" name="{k}" value="{e(v)}">' for k, v in ask.items())
        people = "".join(
            f'<label class="pick"><input type="radio" name="who" value="{w}"{" checked" if w == "noor" else ""}>'
            f'<span><b>{e(name)}</b><small>{e(ABOUT[w])}</small></span></label>'
            for w, (name, _p, _on) in WHO.items())
        notes = "".join(f'<option value="{k}">{e(v)}</option>' for k, v in NOTES.items())
        return page("Practice sign-in", f"""
<p class="kind">Practice sign-in service</p><h1>Who are you today?</h1>
<p>This stands in for Microsoft Entra. Everyone here is made up, there is no password, and nothing leaves this machine.</p>
<form method="post" action="/authorize">{hidden}<fieldset><legend>Pick a person</legend>{people}</fieldset>
<p><label for="kind">What do you hand to the door?</label><br><select id="kind" name="kind">{notes}</select></p>
<p><button>Sign in</button></p></form>""", practice=True)

    @app.post("/authorize")
    def picked():
        ask, who, kind = asked(request.form), request.form.get("who", ""), request.form.get("kind", "good")
        if who not in WHO or kind not in NOTES:
            abort(400)
        if not WHO[who][2]:
            back = {"error": "access_denied", "error_description": "This account is switched off.", "state": ask["state"]}
            return redirect(f"{answer_url}?{urlencode(back)}")
        code = secrets.token_urlsafe(24)
        service.codes[code] = {**ask, "who": who, "kind": kind, "until": time.time() + 60}
        return redirect(f"{answer_url}?{urlencode({'code': code, 'state': ask['state']})}")

    @app.post("/token")
    def token():
        ask = service.codes.pop(request.form.get("code", ""), None)     # good once
        proof = b64(hashlib.sha256(request.form.get("code_verifier", "").encode()).digest())
        if not ask or time.time() > ask["until"] or not secrets.compare_digest(proof, ask["code_challenge"]):
            return jsonify(error="invalid_grant"), 400
        return jsonify(token_type="Bearer", expires_in=LIVES_S, id_token=service.note(ask["who"], ask["nonce"], ask["kind"]))

    return app
