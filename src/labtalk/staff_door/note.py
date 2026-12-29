"""The signed note that says who somebody is, and what we check before we believe it.

The real name of the note is an ID token (OpenID Connect). It is readable by
anyone and changeable by anyone; only the signature says it was not changed.
"""

from __future__ import annotations

import time
from dataclasses import dataclass
from typing import Any

import jwt

CLOCK_SLACK_S = 60      # two computers never agree on the time exactly


class Refused(Exception):
    """The note is not believed. The text is safe to show to the person."""


@dataclass(frozen=True)
class Door:
    """What a good note must say. One directory only, never "any Microsoft account"."""
    issuer: str
    tenant: str
    client: str


@dataclass(frozen=True)
class Visitor:
    badge: str          # "<directory id>/<person id>": permanent, unlike a name or an email address
    name: str           # to say hello with, never to decide with
    until: int


def _audience(c, door, _nonce):
    return c.get("aud") == door.client


def _issuer(c, door, _nonce):
    return c.get("iss") == door.issuer and c.get("tid") == door.tenant


def _time(c, _door, _nonce):
    now = time.time()
    return (isinstance(c.get("exp"), int) and now < c["exp"] + CLOCK_SLACK_S
            and c.get("nbf", 0) <= now + CLOCK_SLACK_S)


def _nonce(c, _door, nonce):
    return bool(nonce) and c.get("nonce") == nonce


def _person(c, _door, _nonce):
    return isinstance(c.get("oid"), str) and bool(c["oid"])


# After the signature, in this order: (what we ask, how, what to say when the answer is no).
CHECKS = {
    "audience": ("Was it made for this door?", _audience, "the note was made for a different app"),
    "issuer": ("Does it come from our own directory?", _issuer, "the note comes from another directory"),
    "time": ("Is it still good?", _time, "the note is out of date"),
    "nonce": ("Does it answer the sign-in we just started?", _nonce, "the note belongs to another sign-in"),
    "person": ("Does it name a person by permanent ID?", _person, "the note does not say who it is about"),
}


def read_signed(token: str, keys: jwt.PyJWKSet) -> dict[str, Any]:
    """The claims, if the signature is right. The algorithm is ours to choose, never the note's."""
    try:
        kid = jwt.get_unverified_header(token).get("kid")
        key = next((k for k in keys.keys if k.key_id == kid), None)
        if key is None:
            raise Refused("the note is signed with a key we do not know")
        # Only the signature here. The other checks are written out below, so that a reader
        # can see each one, and a test can switch each one off.
        return jwt.decode(token, key.key, algorithms=["RS256"],
                          options={"verify_aud": False, "verify_iss": False, "verify_exp": False,
                                   "verify_nbf": False, "verify_iat": False})
    except jwt.PyJWTError:
        raise Refused("the signature does not fit the note: it was changed, or somebody else signed it") from None


def check(token: str, keys: jwt.PyJWKSet, door: Door, nonce: str) -> Visitor:
    claims = read_signed(token, keys)
    for _question, passes, why_not in CHECKS.values():
        if not passes(claims, door, nonce):
            raise Refused(why_not)
    return Visitor(badge=f"{claims['tid']}/{claims['oid']}", name=str(claims.get("name") or "(no name)"),
                   until=claims["exp"])
