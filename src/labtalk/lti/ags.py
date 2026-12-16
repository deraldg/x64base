"""Assignment and Grade Services (AGS) score passback, slice L3 (AIF-194).

Ruling L-d: a grade leaves the tool only through the LabTalk LMS outbox
(src/labtalk/lms/pipe.py). The launch page never posts a score itself:

  student presses "I finished this" -> score_message() -> FileOutbox.enqueue_once
  -> FileOutbox.deliver(LtiAgsTransport) -> platform's line item /scores
  -> receipt in outbox sent/  (or retry, or failed/ with the reason)

The score is a completion score (1 of 1, Completed / FullyGraded). LabTalk has
no auto-graded labs yet, so completion is the only honest score; a graded
check can later fill the same message from a lab's own validator.

Idempotency: the correlation id is a hash of (issuer, line item, learner, item),
so one learner completes one activity once; a second press finds the first
message. The score timestamp is fixed when the message is queued, so a retry
sends exactly the same score. Redaction: the access token lives only in memory
inside one send; receipts and errors never carry it.
"""

from __future__ import annotations

import hashlib
import os
from datetime import UTC, datetime
from typing import Any

import requests
from pylti1p3.assignments_grades import AssignmentsGradesService
from pylti1p3.exception import LtiServiceException
from pylti1p3.grade import Grade
from pylti1p3.service_connector import ServiceConnector
from pylti1p3.tool_config import ToolConfDict

from labtalk.lms.pipe import DeliveryFailed, LmsMessage

from .state import ToolState

AGS_CLAIM = "https://purl.imsglobal.org/spec/lti-ags/claim/endpoint"
SCOPE_SCORE = "https://purl.imsglobal.org/spec/lti-ags/scope/score"
OPERATION = "lti.ags.score"
PROVIDER = "lti"
DEFAULT_TIMEOUT = 15.0


def tool_conf(state: ToolState) -> ToolConfDict | None:
    """PyLTI1p3 config for every registered platform, keys attached."""
    data = state.pylti_config()
    if not data:
        return None
    conf = ToolConfDict(data)
    priv, pub = state.ensure_keys()
    for iss, r in state.platforms().items():
        conf.set_private_key(iss, priv, client_id=r["client_id"])
        conf.set_public_key(iss, pub, client_id=r["client_id"])
    return conf


def endpoint(launch_data: dict[str, Any]) -> dict[str, Any]:
    """The AGS claim of a launch: line item URL and the scopes granted."""
    claim = launch_data.get(AGS_CLAIM) or {}
    return {"lineitem": claim.get("lineitem"), "lineitems": claim.get("lineitems"),
            "scope": list(claim.get("scope") or [])}


def can_score(ags: dict[str, Any]) -> bool:
    return bool(ags.get("lineitem")) and SCOPE_SCORE in (ags.get("scope") or [])


def correlation(iss: str, lineitem: str, sub: str, item: str) -> str:
    raw = "\n".join((OPERATION, iss, lineitem, sub, item)).encode()
    return "ags-" + hashlib.sha256(raw).hexdigest()[:32]


def score_message(*, iss: str, client_id: str, deployment_id: str, lineitem: str,
                  sub: str, item: str, given: float = 1.0, maximum: float = 1.0) -> LmsMessage:
    """One completion score as an LMS outbox envelope."""
    if not (iss and client_id and lineitem and sub and item):
        raise ValueError("a score needs issuer, client id, line item, learner and item")
    if not 0 <= given <= maximum or maximum <= 0:
        raise ValueError("score must satisfy 0 <= given <= maximum, maximum > 0")
    stamp = datetime.now(UTC).isoformat(timespec="milliseconds").replace("+00:00", "Z")
    return LmsMessage(
        operation=OPERATION, provider=PROVIDER,
        correlation_id=correlation(iss, lineitem, sub, item),
        subject={"iss": iss, "client_id": client_id, "deployment_id": str(deployment_id),
                 "lineitem": lineitem, "sub": sub, "labtalk_item": item},
        payload={"scoreGiven": given, "scoreMaximum": maximum,
                 "activityProgress": "Completed", "gradingProgress": "FullyGraded",
                 "timestamp": stamp},
    )


class _TimeoutSession(requests.Session):
    """requests has no default timeout; a hung platform must not hang delivery."""

    def __init__(self, timeout: float) -> None:
        super().__init__()
        self._timeout = timeout
        self.headers["User-Agent"] = "x64base-labtalk-lti/L3"

    def request(self, method, url, **kwargs):  # type: ignore[override]
        kwargs.setdefault("timeout", self._timeout)
        return super().request(method, url, **kwargs)


def _redact(text: str, limit: int = 300) -> str:
    text = " ".join(str(text).split())
    for marker in ("access_token", "Bearer "):
        at = text.find(marker)
        if at >= 0:
            text = text[:at] + "[redacted]"
    return text[:limit]


class LtiAgsTransport:
    """LmsTransport for LTI AGS score posts (one platform call per message)."""

    name = "lti-ags"
    live_delivery = True

    def __init__(self, state: ToolState, timeout: float | None = None,
                 session_factory=None) -> None:
        self.state = state
        self.timeout = timeout or float(os.environ.get("X64BASE_LTI_HTTP_TIMEOUT", DEFAULT_TIMEOUT))
        self._session_factory = session_factory or (lambda: _TimeoutSession(self.timeout))

    def send(self, message: LmsMessage) -> dict[str, Any]:
        message.validate()
        if message.operation != OPERATION:
            raise DeliveryFailed(f"{self.name} does not carry {message.operation!r}", retryable=False)
        sub = message.subject
        conf = tool_conf(self.state)
        known = self.state.platforms().get(sub["iss"]) or {}
        reg = None
        if conf is not None and str(known.get("client_id")) == str(sub["client_id"]):
            reg = conf.find_registration_by_params(sub["iss"], sub["client_id"])
        if reg is None:
            raise DeliveryFailed(f"platform {sub['iss']} / client {sub['client_id']} is not registered",
                                 retryable=False)
        p = message.payload
        grade = (Grade().set_score_given(p["scoreGiven"]).set_score_maximum(p["scoreMaximum"])
                 .set_activity_progress(p["activityProgress"]).set_grading_progress(p["gradingProgress"])
                 .set_timestamp(p["timestamp"]).set_user_id(sub["sub"]))
        connector = ServiceConnector(reg, requests_session=self._session_factory())
        service = AssignmentsGradesService(connector, {"scope": [SCOPE_SCORE], "lineitem": sub["lineitem"]})
        try:
            resp = service.put_grade(grade)
        except LtiServiceException as err:
            code = getattr(getattr(err, "response", None), "status_code", 0) or 0
            retry = code == 429 or code >= 500 or code in (401, 408)
            raise DeliveryFailed(f"HTTP {code}: {_redact(err.response.text if err.response is not None else err)}",
                                 retryable=retry) from None
        except requests.RequestException as err:
            raise DeliveryFailed(f"network: {type(err).__name__}: {_redact(err)}", retryable=True) from None
        body = resp.get("body")
        return {"provider": self.name, "accepted": True,
                "scores_url": sub["lineitem"].split("?")[0].rstrip("/") + "/scores",
                "score_timestamp": p["timestamp"],
                "platform_body": body if isinstance(body, (dict, list)) else _redact(body or "")}
