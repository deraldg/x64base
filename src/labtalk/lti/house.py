"""LTI launch user -> LabTalk house person (AIF-200 slice S5).

The map builds itself from the standard LIS claim, with no hand-kept table:
Moodle fills `person_sourcedid` from the user's idnumber and
`course_section_sourcedid` from the course's idnumber, and its roster service
returns `lis_person_sourcedid` per member. The house seed (S4,
moodle_sandbox.sh house-seed) set those idnumbers to house keys:

    house.<inst>.student.<SID>          house.<inst>.teacher.<TID>
    org.labtalk.<inst>.class.<cls_id>   (the S3 SYSORG key)

Only a sourcedId of exactly that shape, naming a person or class that exists
in the house feed (labtalk/house_schema/feed), is accepted. Anything else --
a real school's student number, an employee id -- is ignored and never kept
(ruling L-g: opaque ids only). Names and e-mails are never read here.

The map itself lives in the tool's private state folder (ruling H-h), next to
launches.jsonl: house_people.json and house_classes.json, mode 0600.
"""

from __future__ import annotations

import json
import re
from datetime import UTC, datetime
from functools import lru_cache
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[3]
FEED = REPO / "labtalk" / "house_schema" / "feed"
LIS_CLAIM = "https://purl.imsglobal.org/spec/lti/claim/lis"

PERSON_RE = re.compile(r"^house\.([a-z][a-z0-9_]{0,15})\.(student|teacher)\.(\d{1,12})$")
CLASS_RE = re.compile(r"^org\.labtalk\.([a-z][a-z0-9_]{0,15})\.class\.([a-z0-9-]{1,24})$")


@lru_cache(maxsize=4)
def _feed_ids(feed: Path = FEED) -> dict[str, frozenset[str]]:
    def col(table: str, name: str) -> frozenset[str]:
        p = feed / f"{table}.psv"
        if not p.is_file():
            return frozenset()
        lines = p.read_text(encoding="utf-8").splitlines()
        i = lines[0].split("|").index(name)
        return frozenset(ln.split("|")[i] for ln in lines[1:] if ln.strip())
    return {"student": col("STUDENTS", "SID"), "teacher": col("TEACHERS", "TID"),
            "class": frozenset(c.lower() for c in col("CLASSES", "CLS_ID"))}


def person(sourcedid: Any, feed: Path = FEED) -> dict[str, str] | None:
    """{'key', 'instance', 'role', 'id'} for a house person sourcedId, else None."""
    m = PERSON_RE.match(str(sourcedid or ""))
    if not m or m[3] not in _feed_ids(feed)[m[2]]:
        return None
    return {"key": m[0], "instance": m[1], "role": m[2], "id": m[3]}


def house_class(sourcedid: Any, feed: Path = FEED) -> dict[str, str] | None:
    """{'key', 'instance', 'cls_id'} for a house class sourcedId, else None."""
    m = CLASS_RE.match(str(sourcedid or ""))
    if not m or m[2] not in _feed_ids(feed)["class"]:
        return None
    return {"key": m[0], "instance": m[1], "cls_id": m[2].upper()}


def from_launch(data: dict[str, Any], feed: Path = FEED) -> dict[str, Any]:
    """The house keys a launch carries; None where it carries none (or a non-house id)."""
    lis = data.get(LIS_CLAIM) or {}
    p = person(lis.get("person_sourcedid"), feed)
    c = house_class(lis.get("course_section_sourcedid"), feed)
    return {"house_person": p["key"] if p else None, "house_role": p["role"] if p else None,
            "house_class": c["key"] if c else None}


def from_member(member: dict[str, Any], feed: Path = FEED) -> str | None:
    """The house person key of one roster (NRPS) member, else None."""
    p = person(member.get("lis_person_sourcedid"), feed)
    return p["key"] if p else None


class HouseMap:
    """(platform, opaque sub) -> house person; (platform, context id) -> house class."""

    PEOPLE = "house_people.json"
    CLASSES = "house_classes.json"

    def __init__(self, home: Path) -> None:
        self.home = Path(home)

    def _load(self, name: str) -> dict[str, Any]:
        p = self.home / name
        return json.loads(p.read_text(encoding="utf-8")) if p.exists() else {}

    def _save(self, name: str, data: dict[str, Any]) -> None:
        from .state import _write_private
        _write_private(self.home / name, (json.dumps(data, indent=1, sort_keys=True) + "\n").encode())

    @staticmethod
    def _k(iss: Any, local: Any) -> str:
        return f"{iss} {local}"

    def _upsert(self, name: str, key: str, field: str, value: str, extra: dict[str, Any]) -> str:
        data = self._load(name)
        now = datetime.now(UTC).isoformat(timespec="seconds")
        row = data.get(key)
        if row and row.get(field) == value:
            row["last_seen"] = now
            row["launches"] = int(row.get("launches", 0)) + 1
            outcome = "seen"
        else:
            outcome = "changed" if row else "new"
            row = {field: value, "first_seen": now, "last_seen": now, "launches": 1, **extra}
        data[key] = row
        self._save(name, data)
        return outcome

    def record(self, summary: dict[str, Any]) -> dict[str, str]:
        """Record what a launch summary maps; returns {'person': outcome, 'class': outcome}."""
        out: dict[str, str] = {}
        iss = summary.get("iss")
        if summary.get("house_person") and summary.get("sub"):
            out["person"] = self._upsert(self.PEOPLE, self._k(iss, summary["sub"]), "person",
                                         summary["house_person"], {"role": summary.get("house_role")})
        if summary.get("house_class") and summary.get("context_id"):
            out["class"] = self._upsert(self.CLASSES, self._k(iss, summary["context_id"]), "class",
                                        summary["house_class"], {})
        return out

    def people(self) -> dict[str, Any]:
        return self._load(self.PEOPLE)

    def classes(self) -> dict[str, Any]:
        return self._load(self.CLASSES)

    def person_for(self, iss: Any, sub: Any) -> str | None:
        row = self.people().get(self._k(iss, sub))
        return row["person"] if row else None

    def forget(self) -> int:
        n = 0
        for name in (self.PEOPLE, self.CLASSES):
            p = self.home / name
            if p.exists():
                n += len(self._load(name))
                p.unlink()
        return n
