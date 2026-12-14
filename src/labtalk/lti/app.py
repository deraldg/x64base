"""Flask app: the three LTI 1.3 tool endpoints plus a hello-learner page.

  GET/POST /lti/login        OIDC third-party initiated login (step 1-2)
  POST     /lti/launch       id_token launch, validated by PyLTI1p3 (step 3-5):
                             a resource link launch shows the hello page, or the
                             LabTalk item named by the custom claim labtalk_item;
                             a Deep Linking request (instructors only) shows the
                             content picker (slice L2)
  POST     /lti/deeplink     the picker's choice -> signed LtiDeepLinkingResponse,
                             auto-posted back to the platform; the link asks the
                             platform for a 1-point grade column (slice L3)
  POST     /lti/complete     a learner's "I finished this": a completion score is
                             queued in the LMS outbox and delivered over AGS (L3)
  POST     /lti/progress     an instructor's "Class progress": the course roster
                             fetched live over NRPS (opaque ids and roles only),
                             joined with each learner's completion state (L4)
  GET      /lti/jwks         the tool's public key set
  GET      /                 health line

Grades leave only through the outbox (ruling L-d, ags.py). The roster (nrps.py)
is fetched live, minimized and never stored (ruling L-g).
Only privacy-safe claims are kept: the opaque `sub`, roles, course and
activity ids/titles (ruling L-g). Name and email are not requested and not
stored even if a platform sends them. A LIS sourcedId is kept only when it is
a LabTalk house key (house.py, AIF-200 S5): the launch user's house person
and the course's house class, mapped in the private state folder.
"""

from __future__ import annotations

import html
from typing import Any

from flask import Flask, abort, jsonify, request
from pylti1p3.contrib.flask import FlaskMessageLaunch, FlaskOIDCLogin, FlaskRequest
from pylti1p3.deep_link import DeepLink
from pylti1p3.deep_link_resource import DeepLinkResource
from pylti1p3.lineitem import LineItem
from pylti1p3.tool_config import ToolConfDict

from labtalk.lms.pipe import FileOutbox

from . import ags, catalog, house, nrps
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
    aud = data.get("aud")
    return {
        "client_id": aud[0] if isinstance(aud, list) else aud,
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
        "labtalk_item": (data.get(CLAIM + "custom") or {}).get(catalog.CUSTOM_KEY),
        "ags": ags.endpoint(data),
        "nrps": nrps.endpoint(data),
        **house.from_launch(data),
    }


DL_CLAIM = "https://purl.imsglobal.org/spec/lti-dl/claim/deep_linking_settings"
DEEP_LINK_REQUEST = "LtiDeepLinkingRequest"


def is_instructor(roles: list[str]) -> bool:
    return any(r in ("Instructor", "Administrator", "ContentDeveloper") for r in roles)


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
<tr><td>House person</td><td id="house-person">{house_person}</td></tr>
<tr><td>House class</td><td id="house-class">{house_class}</td></tr>
</table>
<p><small>Slice L1 (AIF-194): launch only. No grade is sent back yet.
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""

STYLE = """<style>body{font-family:system-ui,sans-serif;max-width:44rem;margin:2rem auto;padding:0 1rem}
table{border-collapse:collapse}td{padding:.25rem .75rem;border-bottom:1px solid #ddd;vertical-align:top}
td:first-child{color:#555}.kind{font-size:.8rem;color:#555;text-transform:uppercase}
li{margin:.4rem 0}button{font:inherit}</style>"""

PICKER = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>LabTalk -- choose content</title>{style}</head>
<body>
<h1 id="picker">Choose LabTalk content</h1>
<p>Course <b id="course">{course}</b>. Pick one item; your LMS creates an activity that opens it.</p>
<form method="post" action="{action}">
<input type="hidden" name="pick" value="{token}">
<ul id="items">
{items}
</ul>
<p><button type="submit">Add to course</button></p>
</form>
<p><small>Slice L2 (AIF-194): items come from labtalk/registries (labs.yaml, lessons.yaml).
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""

ITEM = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>LabTalk -- {title}</title>{style}</head>
<body>
<p class="kind" id="kind">LabTalk {kind}</p>
<h1 id="title">{title}</h1>
<p id="summary">{summary}</p>
<table>
<tr><td>Item</td><td id="item">{item_id}</td></tr>
<tr><td>Status</td><td id="status">{status}</td></tr>
<tr><td>Document</td><td id="doc">{doc}</td></tr>
<tr><td>Course</td><td id="course">{course}</td></tr>
<tr><td>Role</td><td id="roles">{roles}</td></tr>
<tr><td>House person</td><td id="house-person">{house_person}</td></tr>
<tr><td>House class</td><td id="house-class">{house_class}</td></tr>
</table>
{grading}
<p><small>Slices L2-L3 (AIF-194): opened through an LTI 1.3 launch of a deep-linked activity.
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""

DONE_FORM = """<form method="post" action="{action}" id="complete-form">
<input type="hidden" name="ticket" value="{ticket}">
<p><button type="submit" id="complete">I finished this</button>
<small>Sends a completion score (1 of 1) to your course gradebook.</small></p>
</form>"""

SCORE_PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>LabTalk -- completion</title>{style}</head>
<body>
<h1 id="title">{title}</h1>
<p id="score-state" data-state="{state}">{text}</p>
<p><small>Slice L3 (AIF-194): scores leave through the LabTalk LMS outbox with a receipt.
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""

PROGRESS_FORM = """<form method="post" action="{action}" id="progress-form">
<input type="hidden" name="ticket" value="{ticket}">
<p><button type="submit" id="progress">Class progress</button>
<small>Who in this course finished this item (opaque LMS ids only).</small></p>
</form>"""

PROGRESS_PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>LabTalk -- class progress</title>{style}</head>
<body>
<p class="kind">Class progress</p>
<h1 id="title">{title}</h1>
<p id="summary">{finished} of {learners} learners finished. {note}</p>
<table id="roster">
<tr><td><b>LMS id (opaque)</b></td><td><b>House person</b></td><td><b>Role</b></td><td><b>Status</b></td><td><b>This item</b></td></tr>
{rows}
</table>
<p><small>Slice L4 (AIF-194): roster fetched live from the LMS (Names and Role Provisioning
Services); names and email are not requested and not kept, and the roster is not stored.
LTI&reg; is a trademark of the 1EdTech&reg; Consortium, Inc.</small></p>
</body></html>
"""

PROGRESS_TEXT = {"sent": "finished (in gradebook)", "pending": "finished (queued)",
                 "sending": "finished (sending)", "retry": "finished (queued)",
                 "failed": "finished (gradebook refused)", None: "not yet"}

STATE_TEXT = {
    "sent": "Done. Your completion was sent to the course gradebook.",
    "retry": "Saved. The gradebook did not answer yet; your completion is queued and will be sent again.",
    "pending": "Your completion is queued and will be sent to the gradebook.",
    "sending": "Your completion is being sent to the gradebook.",
    "failed": "Your completion was saved but the gradebook refused it; your teacher can see why.",
}


def create_app(state: ToolState | None = None, base_url: str = "") -> Flask:
    state = state or ToolState()
    state.ensure_keys()
    app = Flask(__name__)
    app.secret_key = state.flask_secret()
    app.config["X64_BASE_URL"] = base_url.rstrip("/")

    outbox = FileOutbox(state.outbox_dir)

    def tool_conf() -> ToolConfDict:
        conf = ags.tool_conf(state)
        if conf is None:
            abort(503, "no LMS registered yet: run the register step first")
        return conf

    @app.get("/")
    def health():
        return f"x64base LabTalk LTI tool (AIF-194 L4): {len(state.platforms())} platform(s) registered\n"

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

    e = lambda v: html.escape(str(v if v is not None else ""))  # noqa: E731

    @app.post("/lti/launch")
    def launch():
        ml = FlaskMessageLaunch(FlaskRequest(), tool_conf())
        data = ml.get_launch_data()          # raises on any failed check
        if not state.consume_nonce(str(data.get("iss")), str(data.get("nonce"))):
            abort(400, "id_token nonce already used (replayed launch)")
        s = summarize(data)
        state.record_launch(s)
        house.HouseMap(state.home).record(s)
        not_house = "(not a house person)"
        roles = ", ".join(s["roles"]) or "(none sent)"
        if s["message_type"] == DEEP_LINK_REQUEST:
            return deep_link_picker(data, s)
        if s["labtalk_item"]:
            item = catalog.find(str(s["labtalk_item"]))
            if item is None:
                abort(404, f"unknown LabTalk item {s['labtalk_item']!r}")
            return ITEM.format(
                style=STYLE, kind=e(item.kind), title=e(item.title),
                summary=e(item.summary() or ("(no summary in the teaching document yet)" if item.doc_exists()
                                             else "(the teaching document is not written yet)")),
                item_id=e(item.id), status=e(item.status),
                doc=e((item.doc if item.doc_exists() else f"{item.doc} (not written yet)") if item.doc else "(none)"),
                course=e(s["context_title"]), roles=e(roles), grading=grading_block(s, item),
                house_person=e(s["house_person"] or not_house),
                house_class=e(s["house_class"] or "(not a house class)"),
            )
        who = "instructor" if any("Instructor" in r for r in s["roles"]) else "learner"
        return HELLO.format(
            who=e(who), course=e(s["context_title"]), activity=e(s["resource_link_title"]),
            roles=e(roles), sub=e(s["sub"]), iss=e(s["iss"]),
            deployment=e(s["deployment_id"]), message=e(s["message_type"]),
            version=e(s["version"]),
            house_person=e(s["house_person"] or not_house),
            house_class=e(s["house_class"] or "(not a house class)"),
        )

    def grading_block(s: dict[str, Any], item: catalog.Item) -> str:
        scored = ags.can_score(s["ags"])
        if is_instructor(s["roles"]):
            if not scored:
                return '<p id="grading">This activity has no grade column, so nothing is sent back.</p>'
            note = ('<p id="grading">Learners see an "I finished this" button; their completion '
                    'is sent to this activity\'s grade column (1 point).</p>')
            if not s["nrps"]:
                return note + '<p id="no-roster">The LMS does not offer the course roster here.</p>'
            ticket = state.save_pick({
                "iss": s["iss"], "client_id": s["client_id"], "memberships": s["nrps"],
                "lineitem": s["ags"]["lineitem"], "item": item.id,
            }, kind="roster", ttl=state.COMPLETE_TTL)
            return note + PROGRESS_FORM.format(action=e(app.config["X64_BASE_URL"] + "/lti/progress"),
                                               ticket=e(ticket))
        if not scored:
            return '<p id="grading">This activity has no grade column, so nothing is sent back.</p>'
        corr = ags.correlation(str(s["iss"]), s["ags"]["lineitem"], str(s["sub"]), item.id)
        found = outbox.find_correlation(corr)
        if found:
            return f'<p id="grading" data-state="{e(found[0])}">{e(STATE_TEXT[found[0]])}</p>'
        ticket = state.save_pick({
            "iss": s["iss"], "client_id": s["client_id"], "deployment_id": s["deployment_id"],
            "lineitem": s["ags"]["lineitem"], "sub": s["sub"], "item": item.id,
        }, kind="complete", ttl=state.COMPLETE_TTL)
        return DONE_FORM.format(action=e(app.config["X64_BASE_URL"] + "/lti/complete"), ticket=e(ticket))

    @app.post("/lti/complete")
    def complete():
        t = state.take_pick(request.form.get("ticket", ""), kind="complete")
        if t is None:
            abort(400, "this completion button expired or was already used; open the activity again")
        item = catalog.find(t["item"])
        msg = ags.score_message(iss=t["iss"], client_id=t["client_id"], deployment_id=t["deployment_id"],
                                lineitem=t["lineitem"], sub=t["sub"], item=t["item"])
        audit = {"correlation_id": msg.correlation_id, "labtalk_item": t["item"],
                 "lineitem": t["lineitem"], "iss": t["iss"]}
        path, new = outbox.enqueue_once(msg)
        if not new:
            where = outbox.find_correlation(msg.correlation_id)
            st = where[0] if where else "pending"
            state.record_score({**audit, "event": "duplicate", "state": st})
        else:
            state.record_score({**audit, "event": "queued", "message_id": msg.message_id})
            rows = outbox.deliver(ags.LtiAgsTransport(state), only={msg.message_id})
            st = "pending"
            for row in rows:
                st = row["outcome"]
                state.record_score({**audit, "event": row["outcome"], "message_id": row["message_id"],
                                    "attempts": row["attempts"], "reason": row.get("reason", "")})
        return SCORE_PAGE.format(style=STYLE, title=e(item.title if item else t["item"]),
                                 state=e(st), text=e(STATE_TEXT[st]))

    @app.post("/lti/progress")
    def progress():
        t = state.take_pick(request.form.get("ticket", ""), kind="roster")
        if t is None:
            abort(400, "this class progress button expired or was already used; open the activity again")
        item = catalog.find(t["item"])
        try:
            members = nrps.fetch_members(state, t["iss"], t["client_id"], t["memberships"])
        except nrps.RosterUnavailable as err:
            abort(502, f"the LMS did not return the roster: {err}")
        joined, learners, finished = nrps.join_progress(members, outbox, t["iss"], t["lineitem"], t["item"])
        rows = [f'<tr class="member" data-user="{e(m["user_id"])}" data-state="{e(m["state"] or "none")}">'
                f'<td>{e(m["user_id"])}</td><td class="house">{e(m.get("house_person") or "-")}</td>'
                f'<td>{e(", ".join(m["roles"]))}</td>'
                f'<td>{e(m["status"])}</td><td>{e(PROGRESS_TEXT[m["state"]] if m["learner"] else "-")}</td></tr>'
                for m in joined]
        state.record_launch({"message_type": "RosterView", "iss": t["iss"], "labtalk_item": t["item"],
                             "members": len(members), "learners": learners, "finished": finished})
        return PROGRESS_PAGE.format(style=STYLE, title=e(item.title if item else t["item"]),
                                    finished=finished, learners=learners,
                                    note="Ids are the LMS's own; match them to names in the LMS gradebook. "
                                         "House person shows only for LabTalk house users.",
                                    rows="\n".join(rows))

    def deep_link_picker(data: dict[str, Any], s: dict[str, Any]):
        if not is_instructor(s["roles"]):
            abort(403, "content selection is for instructors only")
        dl = data.get(DL_CLAIM) or {}
        if "ltiResourceLink" not in (dl.get("accept_types") or []):
            abort(400, "the platform does not accept LTI resource links here")
        aud = data.get("aud")
        client_id = aud[0] if isinstance(aud, list) else aud
        token = state.save_pick({
            "iss": s["iss"], "client_id": client_id, "deployment_id": s["deployment_id"],
            "settings": dl, "multiple": bool(dl.get("accept_multiple")),
        })
        rows = []
        for i, it in enumerate(catalog.load_catalog()):
            rows.append(
                f'<li><label><input type="radio" name="item" value="{e(it.id)}"'
                f'{" checked" if i == 0 else ""}> <span class="kind">{e(it.kind)}</span> '
                f'{e(it.title)} <small>({e(it.status)})</small></label></li>')
        return PICKER.format(style=STYLE, course=e(s["context_title"]),
                             action=e(app.config["X64_BASE_URL"] + "/lti/deeplink"),
                             token=e(token), items="\n".join(rows))

    @app.post("/lti/deeplink")
    def deeplink_response():
        pick = state.take_pick(request.form.get("pick", ""))
        if pick is None:
            abort(400, "content selection expired or already used; start again from the LMS")
        item = catalog.find(request.form.get("item", ""))
        if item is None:
            abort(400, "choose one of the listed LabTalk items")
        conf = tool_conf()
        reg = conf.find_registration_by_params(pick["iss"], pick["client_id"])
        if reg is None:
            abort(400, "the platform for this selection is no longer registered")
        # No url (AIF-200 S5): the LTI Deep Linking spec makes the tool's own
        # launch URL the default, and Moodle then saves the activity bound to
        # this tool type (typeid), not as a url-matched typeid 0 activity.
        # Moodle offers the course roster (NRPS) only in a course that holds
        # an activity bound to the type, so a course whose only LabTalk items
        # were deep-linked had no Class progress page.
        resource = (DeepLinkResource()
                    .set_title(item.title)
                    .set_custom_params({catalog.CUSTOM_KEY: item.id})
                    .set_lineitem(LineItem().set_score_maximum(1).set_label(item.title)
                                  .set_resource_id(item.id).set_tag("labtalk-completion")))
        state.record_launch({"message_type": "LtiDeepLinkingResponse", "iss": pick["iss"],
                             "deployment_id": pick["deployment_id"], "labtalk_item": item.id})
        return DeepLink(reg, pick["deployment_id"], pick["settings"]).output_response_form([resource])

    @app.errorhandler(Exception)
    def failed(err):
        code = getattr(err, "code", 400)
        if not isinstance(code, int):
            code = 400
        msg = getattr(err, "description", None) or str(err)
        return (f"LTI launch refused: {html.escape(msg)}\n", code,
                {"Content-Type": "text/plain; charset=utf-8"})

    return app
