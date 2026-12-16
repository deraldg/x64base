"""Names and Role Provisioning Services (NRPS) roster, slice L4 (AIF-194).

Owner ruling L-g: the roster is requested only where a feature needs it and
the owner approves. The feature (approved 2026-12-13) is one page: an
instructor's "Class progress" for a graded LabTalk item, listing each course
member's role and whether they finished the item.

Data minimization, enforced here rather than trusted to the platform:
  - only user_id, roles and status are kept from each member; name, email,
    picture, sourcedId, username and every other field are dropped on read,
    even when a platform sends them;
  - the roster is fetched live for each page view and never written to disk;
    the audit keeps counts only;
  - the access token asks for the membership read scope alone.
"""

from __future__ import annotations

import json
from typing import Any
from urllib.parse import urlparse

import requests
from pylti1p3.exception import LtiServiceException
from pylti1p3.names_roles import NamesRolesProvisioningService
from pylti1p3.service_connector import ServiceConnector

from . import ags
from .state import ToolState

NRPS_CLAIM = "https://purl.imsglobal.org/spec/lti-nrps/claim/namesroleservice"
SCOPE_MEMBERSHIP = "https://purl.imsglobal.org/spec/lti-nrps/scope/contextmembership.readonly"
KEEP = ("user_id", "roles", "status")
MAX_PAGES = 50


class RosterUnavailable(RuntimeError):
    """The platform did not hand over the roster; the text is already redacted."""


def endpoint(launch_data: dict[str, Any]) -> str | None:
    """The context membership URL of a launch, if the platform offers NRPS."""
    claim = launch_data.get(NRPS_CLAIM) or {}
    return claim.get("context_memberships_url") or None


def minimal(member: dict[str, Any]) -> dict[str, Any]:
    """Keep only the opaque id, roles and status (ruling L-g)."""
    out = {k: member.get(k) for k in KEEP}
    from .app import short_role          # one definition of the role short names
    out["roles"] = sorted({short_role(str(r)) for r in (member.get("roles") or [])})
    out["user_id"] = str(out["user_id"] or "")
    out["status"] = out["status"] or "Active"
    # AIF-200 S5: a LIS sourcedId survives only as a house key; any other value is dropped.
    from .house import from_member
    hp = from_member(member)
    if hp:
        out["house_person"] = hp
    return out


def fetch_members(state: ToolState, iss: str, client_id: str, url: str,
                  session_factory=None, timeout: float | None = None) -> list[dict[str, Any]]:
    """All members of the course, minimized. Pages are followed on the same host only."""
    known = state.platforms().get(iss) or {}
    conf = ags.tool_conf(state)
    if conf is None or str(known.get("client_id")) != str(client_id):
        raise RosterUnavailable(f"platform {iss} / client {client_id} is not registered")
    reg = conf.find_registration_by_params(iss, client_id)
    timeout = timeout or ags.LtiAgsTransport(state).timeout
    session = (session_factory or (lambda: ags._TimeoutSession(timeout)))()
    service = NamesRolesProvisioningService(ServiceConnector(reg, requests_session=session),
                                            {"context_memberships_url": url})
    host = urlparse(url).netloc.lower()
    members: list[dict[str, Any]] = []
    page_url: str | None = url
    try:
        for _ in range(MAX_PAGES):
            batch, next_url = service.get_members_page(page_url)
            members.extend(minimal(m) for m in batch)
            if not next_url or urlparse(next_url).netloc.lower() != host:
                break
            page_url = next_url
    except LtiServiceException as err:
        code = getattr(getattr(err, "response", None), "status_code", 0) or 0
        raise RosterUnavailable(f"HTTP {code} from the platform's roster service") from None
    except requests.RequestException as err:
        raise RosterUnavailable(f"network: {type(err).__name__}") from None
    seen: dict[str, dict[str, Any]] = {}
    for m in members:
        if m["user_id"]:
            seen.setdefault(m["user_id"], m)
    return sorted(seen.values(), key=lambda m: (not any(r.startswith("Instructor") for r in m["roles"]),
                                               m["user_id"]))


def join_progress(members: list[dict[str, Any]], outbox, iss: str, lineitem: str,
                  item: str) -> tuple[list[dict[str, Any]], int, int]:
    """Each member plus, for learners, where their completion of item is:
    sent / pending / sending / failed, or None (not yet). Returns rows, learners, finished."""
    from .app import is_instructor
    rows, learners, finished = [], 0, 0
    for m in members:
        learner = "Learner" in m["roles"] and not is_instructor(m["roles"])
        where = None
        if learner:
            learners += 1
            found = outbox.find_correlation(ags.correlation(str(iss), lineitem, m["user_id"], item))
            where = found[0] if found else None
            finished += where is not None
        rows.append({**m, "learner": learner, "state": where})
    return rows, learners, finished


def last_staff_launch(state: ToolState, item: str | None = None) -> dict[str, Any] | None:
    """The newest instructor/admin launch of a graded item that offered the roster:
    the developer's route (cli progress) reuses its roster and line item URLs."""
    from .app import is_instructor
    path = state.home / state.LAUNCHES
    if not path.exists():
        return None
    for line in reversed(path.read_text(encoding="utf-8").splitlines()):
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if (is_instructor(row.get("roles") or []) and row.get("nrps") and row.get("labtalk_item")
                and (row.get("ags") or {}).get("lineitem") and (item is None or row["labtalk_item"] == item)):
            return row
    return None
