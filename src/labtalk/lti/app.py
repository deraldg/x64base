"""Flask app: the three LTI 1.3 tool endpoints plus a hello-learner page.

  GET/POST /lti/login   OIDC third-party initiated login (step 1-2)
  POST     /lti/launch  id_token launch, validated by PyLTI1p3 (step 3-5)
  GET      /lti/jwks    the tool's public key set
  GET      /            health line

Slice L1 reads the launch and shows it. No grades, roster or deep linking yet.
Only privacy-safe claims are kept: the opaque `sub`, roles, course and
activity ids/titles (ruling L-g). Name and email are not requested and not
stored even if a platform sends them.
"""

from __future__ import annotations

import html
from typing import Any

from flask import Flask, abort, jsonify, request
from pylti1p3.contrib.flask import FlaskMessageLaunch, FlaskOIDCLogin, FlaskRequest
from pylti1p3.tool_config import ToolConfDict

from .state import ToolState

CLAIM = "https://purl.imsglobal.org/spec/lti/claim/"
ROLE_PREFIXES = (
    "http://purl.imsglobal.org/vocab/lis/v2/membership#",
    "http://purl.imsglobal.org/vocab/lis/v2/institution/person#",
    "http://purl.imsglobal.org/vocab/lis/v2/system/person#",
)


def short_role(uri: str) -> str:
    for p in ROLE_PREFIXES:
        if uri.startswith(p):
            return uri[len(p):]
    return uri


def summarize(data: dict[str, Any]) -> dict[str, Any]:
    ctx = data.get(CLAIM + "context") or {}
    link = data.get(CLAIM + "resource_link") or {}
    return {
        "iss": data.get("iss"),
        "deployment_id": data.get(CLAIM + "deployment_id"),
        "message_type": data.get(CLAIM + "message_type"),
        "version": data.get(CLAIM + "version"),
        "sub": data.get("sub"),
        "roles": sorted({short_role(r) for r in data.get(CLAIM + "roles", [])}),
        "context_id": ctx.get("id"),
        "context_title": ctx.get("title"),
        "resource_link_id": link.get("id"),
        "resource_link_title": link.get("title"),
    }


HELLO = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>LabTalk -- LTI launch</title>
<style>body{{font-family:system-ui,sans-serif;max-width:40rem;margin:2rem auto;padding:0 1rem}}
table{{border-collapse:collapse}}td{{padding:.25rem .75rem;border-bottom:1px solid #ddd}}
td:first-child{{color:#555}}</style></head>
<body>
<h1 id="hello">Hello, {who}</h1>
<p>You reached the x64base LabTalk tool through an LTI 1.3 launch.</p>
<table>
<tr><td>Course</td><td id="course">{course}</td></tr>
<tr><td>Activity</td><td id="activity">{activity}</td></tr>
<tr><td>Role</td><td id="roles">{roles}</td></tr>
<tr><td>Your id at the LMS (opaque)</td><td id="sub">{sub}</td></tr>
<tr><td>Platform</td><td id="iss">{iss}</td></tr>
<tr><td>Deployment</td><td id="deployment">{deployment}</td></tr>
<tr><td>Message</td><td id="message">{message} {version}</td></tr>
</table>
<p><small>Slice L1 (AIF-194): launch only. No grade is sent back yet.
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""


def create_app(state: ToolState | None = None, base_url: str = "") -> Flask:
    state = state or ToolState()
    state.ensure_keys()
    app = Flask(__name__)
    app.secret_key = state.flask_secret()
    app.config["X64_BASE_URL"] = base_url.rstrip("/")

    def tool_conf() -> ToolConfDict:
        conf_data = state.pylti_config()
        if not conf_data:
            abort(503, "no LMS registered yet: run the register step first")
        conf = ToolConfDict(conf_data)
        priv, pub = state.ensure_keys()
        for iss, r in state.platforms().items():
            conf.set_private_key(iss, priv, client_id=r["client_id"])
            conf.set_public_key(iss, pub, client_id=r["client_id"])
        return conf

    @app.get("/")
    def health():
        return f"x64base LabTalk LTI tool (AIF-194 L1): {len(state.platforms())} platform(s) registered\n"

    @app.get("/lti/jwks")
    def jwks():
        return jsonify(state.jwks())

    @app.route("/lti/login", methods=["GET", "POST"])
    def login():
        target = request.values.get("target_link_uri", "")
        base = app.config["X64_BASE_URL"]
        if not target or (base and not target.startswith(base + "/")):
            abort(400, "target_link_uri missing or not this tool")
        oidc = FlaskOIDCLogin(FlaskRequest(), tool_conf())
        return oidc.redirect(target)

    @app.post("/lti/launch")
    def launch():
        ml = FlaskMessageLaunch(FlaskRequest(), tool_conf())
        data = ml.get_launch_data()          # raises on any failed check
        if not state.consume_nonce(str(data.get("iss")), str(data.get("nonce"))):
            abort(400, "id_token nonce already used (replayed launch)")
        s = summarize(data)
        state.record_launch(s)
        roles = ", ".join(s["roles"]) or "(none sent)"
        who = "instructor" if any("Instructor" in r for r in s["roles"]) else "learner"
        e = lambda v: html.escape(str(v if v is not None else ""))  # noqa: E731
        return HELLO.format(
            who=e(who), course=e(s["context_title"]), activity=e(s["resource_link_title"]),
            roles=e(roles), sub=e(s["sub"]), iss=e(s["iss"]),
            deployment=e(s["deployment_id"]), message=e(s["message_type"]),
            version=e(s["version"]),
        )

    @app.errorhandler(Exception)
    def failed(err):
        code = getattr(err, "code", 400)
        if not isinstance(code, int):
            code = 400
        msg = getattr(err, "description", None) or str(err)
        return (f"LTI launch refused: {html.escape(msg)}\n", code,
                {"Content-Type": "text/plain; charset=utf-8"})

    return app
